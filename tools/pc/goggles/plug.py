"""plug.py state|on|off : the "Heater" plug the goggles hang on, over the home network. Reads the key from plug.json next to it and never prints it.
Off only when nobody records, copies or installs: check that first."""
import hashlib, json, os, sys, time, urllib.request, uuid
c = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'plug.json'), encoding='utf-8-sig'))
def ask(method, ns, payload):
    m, t = uuid.uuid4().hex, int(time.time())
    h = dict(messageId=m, method=method, namespace=ns, timestamp=t, payloadVersion=1, sign=hashlib.md5((m + c['key'] + str(t)).encode()).hexdigest())
    h['from'] = 'http://%s/config' % c['ip']
    r = urllib.request.Request('http://%s/config' % c['ip'], json.dumps(dict(header=h, payload=payload)).encode(), {'Content-Type': 'application/json'})
    a = json.loads(urllib.request.urlopen(r, timeout=8).read())
    if a['header']['method'] == 'ERROR': sys.exit('plug says: %s' % a['payload'])
    return a['payload']
w = sys.argv[1] if len(sys.argv) > 1 else 'state'
if w in ('on', 'off'): ask('SET', 'Appliance.Control.ToggleX', {'togglex': {'channel': 0, 'onoff': int(w == 'on')}}); time.sleep(1)
a = ask('GET', 'Appliance.System.All', {})['all']
print('plug', 'ON' if a['digest']['togglex'][0]['onoff'] else 'OFF', a['system']['hardware'].get('type'))
try: print('%.1f W' % (ask('GET', 'Appliance.Control.Electricity', {'electricity': {'channel': 0}})['electricity']['power'] / 1000))
except SystemExit: pass
