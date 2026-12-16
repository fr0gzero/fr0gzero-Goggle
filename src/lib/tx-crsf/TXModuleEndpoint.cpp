#include "TXModuleEndpoint.h"

#include "rxtx_intf.h"
#include "CRSFRouter.h"
#include "CRSFHandset.h"
#include "logging.h"

#include "FHSS.h"
#include "device.h"
#include "msp.h"
#include "msptypes.h"
#include "config.h"
#include "devBackpack.h"

#if defined(PLATFORM_ESP32)
RTC_DATA_ATTR int rtcModelId = 0;
#endif

void ModelUpdateReq();

void TXModuleEndpoint::begin()
{
#if defined(PLATFORM_ESP32)
    if (esp_reset_reason() != ESP_RST_POWERON)
    {
        modelId = rtcModelId;
        ModelUpdateReq();
    }
#endif
    registerParameters();
}

bool TXModuleEndpoint::handleRaw(const crsf_header_t *message)
{
    if (message->type == CRSF_FRAMETYPE_RC_CHANNELS_PACKED)
    {
        RcPacketToChannelsData(message);
        return true;    // do NOT forward channel data via CRSF, as we have 'magic' OTA encoding
    }
    // fr0gOS 6.4: the radio's own battery, pushed once a second by the fr0gbat Lua script on the handset
    // (crossfireTelemetryPush 0x0C {0xF4, centivolts hi, lo}). It goes to the goggle through the backpack only:
    // consumed here, so it never goes over the air to the quad.
    if (message->type == CRSF_FRAMETYPE_RPM && message->frame_size >= 5 && ((const uint8_t *)message)[3] == 0xF4)
    {
        sendCRSFTelemetryToBackpack((const uint8_t *)message);
        return true;
    }
    return false;
}

void TXModuleEndpoint::handleMessage(const crsf_header_t *message)
{
    const crsf_frame_type_e packetType = message->type;

    const auto extMessage = (crsf_ext_header_t *)message;
    if (handleRxTxMessage(message))
    {
        return;
    }

    // Enter Binding Mode
    if (packetType == CRSF_FRAMETYPE_COMMAND
        && extMessage->frame_size >= 6 // official CRSF has 7 bytes with two CRCs
        && extMessage->payload[0] == CRSF_COMMAND_SUBCMD_RX
        && extMessage->payload[1] == CRSF_COMMAND_SUBCMD_RX_BIND)
    {
        EnterBindingModeSafely();
    }
    else if (packetType == CRSF_FRAMETYPE_COMMAND
        && extMessage->payload[0] == CRSF_COMMAND_SUBCMD_RX
        && extMessage->payload[1] == CRSF_COMMAND_MODEL_SELECT_ID)
    {
        modelId = extMessage->payload[2];
#if defined(PLATFORM_ESP32)
        rtcModelId = modelId;
#endif
        ModelUpdateReq();
    }
    else if (packetType == CRSF_FRAMETYPE_DEVICE_PING
        || packetType == CRSF_FRAMETYPE_PARAMETER_READ
        || packetType == CRSF_FRAMETYPE_PARAMETER_WRITE)
    {
        if (packetType == CRSF_FRAMETYPE_PARAMETER_WRITE)
        {
            if (extMessage->payload[0] == 0)
            {
                // special case for elrs linkstat request
                DBGVLN("ELRS status request");
                sendELRSstatus(extMessage->orig_addr);
            }
            else if (extMessage->payload[0] == 0x2E)
            {
                supressCriticalErrors();
            }
        }
        parameterUpdateReq(extMessage->orig_addr, packetType, extMessage->payload[0], extMessage->payload + 1);
    }
}

void TXModuleEndpoint::RcPacketToChannelsData(const crsf_header_t *message) // data is packed as 11 bits per channel
{
    const auto payload = (uint8_t *)message + sizeof(crsf_header_t);
    constexpr unsigned srcBits = 11;
    constexpr unsigned dstBits = 11;
    constexpr unsigned inputChannelMask = (1 << srcBits) - 1;
    constexpr unsigned precisionShift = dstBits - srcBits;

    uint32_t localChannelData[CRSF_NUM_CHANNELS];

    // code from BetaFlight rx/crsf.cpp / bitpacker_unpack
    uint8_t bitsMerged = 0;
    uint32_t readValue = 0;
    unsigned readByteIndex = 0;
    for (uint32_t & n : localChannelData)
    {
        while (bitsMerged < srcBits)
        {
            const uint8_t readByte = payload[readByteIndex++];
            readValue |= ((uint32_t) readByte) << bitsMerged;
            bitsMerged += 8;
        }
        //printf("rv=%x(%x) bm=%u\n", readValue, (readValue & inputChannelMask), bitsMerged);
        n = (readValue & inputChannelMask) << precisionShift;
        readValue >>= srcBits;
        bitsMerged -= srcBits;
    }

    handset->PerformChannelOverrides(localChannelData, CRSF_NUM_CHANNELS);

    //
    // sends channel data and also communicates commanded armed status in arming mode Switch.
    // frame len 24 -> arming mode CH5: use channel 5 value
    // frame len 25 -> use status byte for arming mode, commanded arming status
    //
    // ARMMODE_CH5 | ARMED | Meaning
    //      0      |   0   | Arm using Switch, not armed
    //      0      |   1   | Arm using Switch, is armed
    //      1      |   x   | Arm using CH5, armed/not armed depending on CH5 value
    //

    bool armCmd;
    if (message->frame_size == CRSF_FRAME_SIZE(sizeof(crsf_channels_t)))
    {
        armCmd = CRSF_to_BIT(localChannelData[AUX1]);       // no status byte present, us CH5 to arm
    }
    else
    {
        const uint8_t status = payload[readByteIndex];
        if (status & CRSF_CHANNELS_STATUS_ARMING_MODE_CH5)
        {
            armCmd = CRSF_to_BIT(localChannelData[AUX1]);   // status byte present and Arm using CH5 selected
        }
        else
        {
            armCmd = status & CRSF_CHANNELS_STATUS_ARMED;   // status byte present and Arm using Switch selected
        }
    }

    // fr0gOS 6.8: the arm switch has to be off for 0.3 s before the quad is told to disarm. A blip of the arm
    // channel (switch contact, a brushed switch) disarmed 4-1 and 5-1 mid-flight with the link solid; Betaflight
    // has no setting for it, so the radio holds the armed state through anything shorter. Arming is instant.
    {
        constexpr uint32_t FR0G_DISARM_HOLD_MS = 300;
        static bool held = false;
        static uint32_t lowSince = 0, highVal = CRSF_CHANNEL_VALUE_2000;
        const uint32_t now = millis();
        if (armCmd)
        {
            held = true, lowSince = 0;
            if (CRSF_to_BIT(localChannelData[AUX1]))
                highVal = localChannelData[AUX1];
        }
        else if (held)
        {
            if (!lowSince)
                lowSince = now | 1;
            if (now - lowSince < FR0G_DISARM_HOLD_MS)
            {
                armCmd = true;
                if (!CRSF_to_BIT(localChannelData[AUX1]))
                    localChannelData[AUX1] = highVal;   // CH5 arming: keep the channel high too
            }
            else
                held = false;
        }
    }

    // monitoring arming state
    if (isArmed != armCmd)
    {
        isArmed = armCmd;
#if defined(PLATFORM_ESP32)
        devicesTriggerEvent(EVENT_ARM_FLAG_CHANGED);
#endif
    }

    handset->RCDataReceived(localChannelData, CRSF_NUM_CHANNELS);
}
