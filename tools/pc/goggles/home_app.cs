// fr0g HOME: the goggles' power and the two lights, one click each. Only talks to things on the home network. No installing, nothing else needed
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("fr0g HOME")]
[assembly: AssemblyVersion("1.0.0.0")]

static class Net {
    public static byte[] Ask(string ip, int port, byte[][] send, Func<byte[], bool> enough, int ms) {
        using (var c = new TcpClient()) {
            var a = c.BeginConnect(ip, port, null, null);
            if (!a.AsyncWaitHandle.WaitOne(1500)) throw new Exception("no answer");
            c.EndConnect(a);
            c.NoDelay = true;
            var s = c.GetStream();
            s.ReadTimeout = 300; s.WriteTimeout = 1500;
            foreach (var m in send) { s.Write(m, 0, m.Length); if (send.Length > 1) Thread.Sleep(120); }
            var got = new List<byte>(); var buf = new byte[2048]; var w = Stopwatch.StartNew();
            while (enough != null && w.ElapsedMilliseconds < ms) {
                try { int n = s.Read(buf, 0, buf.Length); if (n <= 0) break; for (int i = 0; i < n; i++) got.Add(buf[i]); if (enough(got.ToArray())) break; }
                catch (IOException) { }
            }
            if (enough == null) Thread.Sleep(150);
            return got.ToArray();
        }
    }
    public static T Try<T>(int times, Func<T> f) {   // Wi-Fi things miss a message now and then: ask again before saying it's broken
        for (int i = 1; ; i++) try { return f(); } catch (Exception) { if (i >= times) throw; Thread.Sleep(250 * i); }
    }
    public static List<string> Homes() {
        var l = new List<string>();
        foreach (var a in Dns.GetHostAddresses(Dns.GetHostName())) {
            var b = a.GetAddressBytes();
            if (b.Length == 4 && b[0] == 192 && b[1] == 168) { var p = b[0] + "." + b[1] + "." + b[2] + "."; if (!l.Contains(p)) l.Add(p); }
        }
        return l;
    }
}

class Plug {
    public string Ip, Key, File_; public bool On; public double Watt = -1;
    static string Md5(string s) { using (var m = MD5.Create()) { var b = new StringBuilder(); foreach (var x in m.ComputeHash(Encoding.UTF8.GetBytes(s))) b.Append(x.ToString("x2")); return b.ToString(); } }
    public bool Load(string file) {
        File_ = file;
        if (!File.Exists(file)) return false;
        var t = File.ReadAllText(file);
        Ip = Regex.Match(t, "\"ip\"\\s*:\\s*\"([^\"]+)\"").Groups[1].Value; Key = Regex.Match(t, "\"key\"\\s*:\\s*\"([^\"]*)\"").Groups[1].Value;
        return Ip != "";
    }
    string Ask(string method, string ns, string payload, string ip = null) {
        ip = ip ?? Ip;
        string id = Guid.NewGuid().ToString("N"); long t = (long)(DateTime.UtcNow - new DateTime(1970, 1, 1)).TotalSeconds;
        string body = "{\"header\":{\"messageId\":\"" + id + "\",\"method\":\"" + method + "\",\"from\":\"http://" + ip + "/config\",\"namespace\":\"" + ns + "\",\"timestamp\":" + t + ",\"sign\":\"" + Md5(id + Key + t) + "\",\"payloadVersion\":1},\"payload\":" + payload + "}";
        var b = Encoding.UTF8.GetBytes(body);
        int port = 80; string host = ip; if (ip.Contains(":")) { host = ip.Split(':')[0]; port = int.Parse(ip.Split(':')[1]); }
        var head = Encoding.ASCII.GetBytes("POST /config HTTP/1.1\r\nHost: " + ip + "\r\nContent-Type: application/json\r\nContent-Length: " + b.Length + "\r\nConnection: close\r\n\r\n");
        var all = new byte[head.Length + b.Length]; head.CopyTo(all, 0); b.CopyTo(all, head.Length);
        var r = Encoding.UTF8.GetString(Net.Ask(host, port, new[] { all }, x => Whole(x), 4000));
        if (r.IndexOf("\"payload\"") < 0) throw new Exception("no answer");
        if (r.Contains("\"method\":\"ERROR\"")) throw new Exception("the plug refused: run PLUG_LOGIN.bat again");
        return r;
    }
    static bool Whole(byte[] x) {
        var s = Encoding.UTF8.GetString(x); int i = s.IndexOf("\r\n\r\n"); if (i < 0) return false;
        var m = Regex.Match(s, "Content-Length:\\s*(\\d+)", RegexOptions.IgnoreCase);
        return m.Success && x.Length >= i + 4 + int.Parse(m.Groups[1].Value);
    }
    void Read1() {
        var r = Ask("GET", "Appliance.System.All", "{}");
        var m = Regex.Match(r, "\"togglex\"\\s*:\\s*\\[.*?\"onoff\"\\s*:\\s*(\\d)", RegexOptions.Singleline);
        if (!m.Success) throw new Exception("odd answer");
        On = m.Groups[1].Value == "1";
        try { var p = Regex.Match(Ask("GET", "Appliance.Control.Electricity", "{\"electricity\":{\"channel\":0}}"), "\"power\"\\s*:\\s*(\\d+)"); Watt = p.Success ? int.Parse(p.Groups[1].Value) / 1000.0 : -1; } catch { Watt = -1; }
    }
    public void Read() { Net.Try(3, () => { Read1(); return 0; }); }
    public void Set(bool on) {   // not done until the plug itself says so
        Net.Try(6, () => {
            Ask("SET", "Appliance.Control.ToggleX", "{\"togglex\":{\"channel\":0,\"onoff\":" + (on ? 1 : 0) + "}}");
            Thread.Sleep(400); Read();
            if (On != on) throw new Exception("it didn't switch");
            return 0;
        });
    }
    public bool Search() {   // the router may have given it another address
        string hit = null; var th = new List<Thread>();
        foreach (var p in Net.Homes()) for (int i = 1; i < 255; i++) {
            string ip = p + i; var t = new Thread(() => { try { if (Ask("GET", "Appliance.System.All", "{}", ip).Contains("togglex")) hit = ip; } catch { } }); t.IsBackground = true; t.Start(); th.Add(t);
        }
        foreach (var t in th) t.Join(7000);
        if (hit == null) return false;
        Ip = hit; try { File.WriteAllText(File_, "{\"ip\":\"" + Ip + "\",\"key\":\"" + Key + "\"}"); } catch { }
        return true;
    }
}

class Lamp {
    public string Name, Id, Ip; public bool On; public int Bright = 100, Hue, Sat; public bool White = true; public int Cool;
    static int n;
    public static byte[] Msg(params int[] b) { var r = new byte[b.Length + 1]; int s = 0; for (int i = 0; i < b.Length; i++) { r[i] = (byte)b[i]; s += b[i]; } r[b.Length] = (byte)s; return r; }
    public static byte[] Wrap(byte[] inner, int ver, int count) {
        var l = new List<int> { 0xb0, 0xb1, 0xb2, 0xb3, 0, 1, ver, count, inner.Length >> 8, inner.Length & 255 }; foreach (var x in inner) l.Add(x); return Msg(l.ToArray());
    }
    static byte[] P25(int mode, int h, int s, int v, int t, int w) { n = n + 1 & 255; return Wrap(new byte[] { 0xe0, 1, 0, (byte)mode, (byte)h, (byte)s, (byte)v, (byte)t, (byte)w, 0, 0, 0x14, 0, 0 }, 2, n); }
    static byte[] State(byte[] b) {
        for (int i = 0; i + 14 <= b.Length; i++) if (b[i] == 0x81) { int s = 0; for (int k = 0; k < 13; k++) s += b[i + k]; if ((s & 255) == b[i + 13]) { var r = new byte[14]; Array.Copy(b, i, r, 0, 14); return r; } }
        return null;
    }
    byte[][] One(params byte[][] m) { return m; }
    void Talk(byte[][] m) { string h = Ip; int p = 5577; if (h.Contains(":")) { p = int.Parse(h.Split(':')[1]); h = h.Split(':')[0]; } Net.Ask(h, p, m, null, 0); }
    void Read1() {
        string h = Ip; int p = 5577; if (h.Contains(":")) { p = int.Parse(h.Split(':')[1]); h = h.Split(':')[0]; }
        var s = State(Net.Ask(h, p, One(Msg(0x81, 0x8a, 0x8b)), x => State(x) != null, 2000));
        if (s == null) throw new Exception("no answer");
        On = s[2] == 0x23;
        int max = Math.Max(s[6], Math.Max(s[7], s[8])), w = s[9] + s[11];
        if (max > 0) { White = false; Bright = Math.Max(1, (int)Math.Round(max / 2.55)); var c = Color.FromArgb(s[6], s[7], s[8]); Hue = (int)c.GetHue(); Sat = 100 * (max - Math.Min(s[6], Math.Min(s[7], s[8]))) / max; }
        else if (w > 0) { White = true; Bright = Math.Max(1, (int)Math.Round(w / 2.55)); Cool = 100 * s[11] / w; }
    }
    public void Read() { Net.Try(3, () => { Read1(); return 0; }); }
    public void Power(bool on) { Net.Try(5, () => { Talk(One(Msg(0x71, on ? 0x23 : 0x24, 0x0f))); Thread.Sleep(350); Read1(); if (On != on) throw new Exception("it didn't switch"); return 0; }); }
    public void Look(bool white, int cool, int hue, int sat, int bright) {
        bright = Math.Max(1, Math.Min(100, bright));
        Net.Try(4, () => {
            var m = white ? P25(0xb1, 0, 0, 0, cool, bright) : P25(0xa1, hue / 2, sat, bright, 0, 0);
            Talk(On ? One(m) : One(Msg(0x71, 0x23, 0x0f), m)); Thread.Sleep(450); Read1();
            if (!On) throw new Exception("it didn't switch");
            return 0;
        });
    }
    public static void Search(Lamp[] ls) {   // by their own numbers, wherever the router has put them
        foreach (var p in Net.Homes()) try {
            using (var u = new UdpClient(0)) {
                u.EnableBroadcast = true; u.Client.ReceiveTimeout = 600; var q = Encoding.ASCII.GetBytes("HF-A11ASSISTHREAD");
                for (int k = 0; k < 4; k++) {
                    u.Send(q, q.Length, p + "255", 48899);
                    try { while (true) { var f = new IPEndPoint(IPAddress.Any, 0); var a = Encoding.ASCII.GetString(u.Receive(ref f)).Split(','); if (a.Length > 1) foreach (var l in ls) if (l.Id == a[1].Trim()) l.Ip = f.Address.ToString(); } } catch (SocketException) { }
                }
            }
        } catch { }
    }
}

static class Theme {
    public static readonly Color Green = Color.FromArgb(57, 255, 90), Dim = Color.FromArgb(70, 104, 80), Line = Color.FromArgb(22, 44, 28), Back = Color.FromArgb(7, 11, 8), Red = Color.FromArgb(255, 82, 82), Yellow = Color.FromArgb(255, 214, 60), Soft = Color.FromArgb(150, 178, 156), White = Color.FromArgb(232, 244, 235);
    public static float Z = 1;   // how much bigger, on a screen with big pixels
    public static Font F(float px, bool bold = false, string name = "Consolas") { return new Font(name, px * Z, bold ? FontStyle.Bold : FontStyle.Regular, GraphicsUnit.Pixel); }
    public static Color Mix(Color a, Color b, float t) { t = Math.Max(0, Math.Min(1, t)); return Color.FromArgb((int)(a.R + (b.R - a.R) * t), (int)(a.G + (b.G - a.G) * t), (int)(a.B + (b.B - a.B) * t)); }
    public static GraphicsPath Pill(RectangleF r) { var p = new GraphicsPath(); float d = r.Height; p.AddArc(r.X, r.Y, d, d, 90, 180); p.AddArc(r.Right - d, r.Y, d, d, 270, 180); p.CloseFigure(); return p; }
}
// One small panel, drawn whole: three switches, two sliders, colours, and a line that says what is going on
// Its own name and icon in Windows, so the taskbar shows fr0g HOME and not PowerShell, and a pin opens it again
static class Shortcut {
    const string ID = "fr0gzero.fr0gHOME";
    [DllImport("shell32.dll", CharSet = CharSet.Unicode, PreserveSig = false)] static extern void SetCurrentProcessExplicitAppUserModelID(string id);
    [ComImport, Guid("00021401-0000-0000-C000-000000000046")] class Link { }
    [ComImport, Guid("000214F9-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IShellLinkW {
        void GetPath(IntPtr f, int n, IntPtr d, uint fl); void GetIDList(out IntPtr p); void SetIDList(IntPtr p);
        void GetDescription(IntPtr s, int n); void SetDescription([MarshalAs(UnmanagedType.LPWStr)] string s);
        void GetWorkingDirectory(IntPtr s, int n); void SetWorkingDirectory([MarshalAs(UnmanagedType.LPWStr)] string s);
        void GetArguments(IntPtr s, int n); void SetArguments([MarshalAs(UnmanagedType.LPWStr)] string s);
        void GetHotkey(out short k); void SetHotkey(short k); void GetShowCmd(out int c); void SetShowCmd(int c);
        void GetIconLocation(IntPtr s, int n, out int i); void SetIconLocation([MarshalAs(UnmanagedType.LPWStr)] string s, int i);
        void SetRelativePath([MarshalAs(UnmanagedType.LPWStr)] string s, uint r); void Resolve(IntPtr h, uint f); void SetPath([MarshalAs(UnmanagedType.LPWStr)] string s);
    }
    [StructLayout(LayoutKind.Sequential, Pack = 4)] struct Key { public Guid F; public uint P; }
    [StructLayout(LayoutKind.Sequential)] struct Var { public ushort T, A, B, C; public IntPtr V, W; }
    [ComImport, Guid("886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IPropertyStore {
        void GetCount(out uint n); void GetAt(uint i, out Key k); void GetValue(ref Key k, out Var v); void SetValue(ref Key k, ref Var v); void Commit();
    }
    public static void Use(string dir, Action<string> log) {
        SetCurrentProcessExplicitAppUserModelID(ID);
        dir = Path.GetFullPath(dir);
        foreach (var to in new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), "fr0g HOME.lnk"), Path.Combine(dir, "fr0g HOME.lnk") }) {
            if (File.Exists(to) && Encoding.Default.GetString(File.ReadAllBytes(to)).IndexOf("conhost.exe", StringComparison.OrdinalIgnoreCase) >= 0) continue;   // conhost: no Terminal window left sitting in the taskbar
            var l = (IShellLinkW)new Link();
            l.SetPath(Path.Combine(Environment.SystemDirectory, "conhost.exe"));
            l.SetArguments("powershell.exe -NoProfile -STA -WindowStyle Hidden -ExecutionPolicy Bypass -File \"" + Path.Combine(dir, "goggles", "home.ps1") + "\"");
            l.SetWorkingDirectory(dir); l.SetDescription("Goggles power and lights"); l.SetShowCmd(7); l.SetIconLocation(Path.Combine(dir, "goggles", "home.ico"), 0);
            var k = new Key { F = new Guid("9F4C2855-9F79-4B39-A8D0-E1D42DE1D5F3"), P = 5 }; var v = new Var { T = 31, V = Marshal.StringToCoTaskMemUni(ID) };
            try { var s = (IPropertyStore)l; s.SetValue(ref k, ref v); s.Commit(); } finally { Marshal.FreeCoTaskMem(v.V); }
            ((System.Runtime.InteropServices.ComTypes.IPersistFile)l).Save(to, true); log("shortcut made: " + to);
        }
    }
}
public class Home : Form {
    const int WW = 300, HH = 256;
    static readonly int[] Y = { 36, 80, 130, 180 };   // where each row starts
    static readonly object[][] CS = { new object[] { 0xFFC477, true, 0 }, new object[] { 0xF4F8FF, true, 100 }, new object[] { 0x39FF5A, false, 120 }, new object[] { 0xFF3030, false, 0 }, new object[] { 0xB05CFF, false, 276 }, new object[] { 0x3C78FF, false, 230 }, new object[] { 0xFF9A1F, false, 30 }, new object[] { 0x28E0FF, false, 188 } };
    static readonly string[] NAME = { "GOGGLES", "BED LIGHT", "ROOM LIGHT", "LIGHT 3" };
    class Hit { public RectangleF R; public Action Do; public string Id; public int Drag = -1; }
    [DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(IntPtr h, int a, ref int v, int n);
    static string logFile;
    static void Log(string t) { try { lock (typeof(Home)) File.AppendAllText(logFile, DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss ") + t + "\r\n"); } catch { } }
    readonly Plug plug = new Plug(); readonly Lamp[] lamps; readonly bool[] busy = new bool[4], known = new bool[4], said = new bool[4], wrong = new bool[4]; readonly string[] note = { "", "", "", "" }; readonly int[] miss = new int[4], val = { 0, 100, 100, 100 }, col = { -1, -1, -1, -1 };
    readonly bool[] want = new bool[4]; readonly float[] knob = new float[4]; readonly string dir; readonly System.Windows.Forms.Timer tick = new System.Windows.Forms.Timer(), anim = new System.Windows.Forms.Timer(); readonly List<Hit> hits = new List<Hit>(); readonly ToolTip tip = new ToolTip();
    bool havePlug, looked, moving; int drag = -1, frame; string over = "", tipped = ""; Point grab; readonly int[] rain = new int[23]; readonly Random rnd = new Random();
    readonly Font fName, fSmall, fTitle;
    protected override CreateParams CreateParams { get { var c = base.CreateParams; c.Style |= 0x20000 | 0x80000; c.ClassStyle |= 0x20000; return c; } }   // it can be minimised from the taskbar, and has a shadow
    Home(string dir) {
        this.dir = dir; try { using (var g = CreateGraphics()) Theme.Z = Math.Max(1, g.DpiX / 96f); } catch { }
        fName = Theme.F(13, true); fSmall = Theme.F(11); fTitle = Theme.F(14, true);
        Text = "fr0g HOME"; BackColor = Theme.Back; FormBorderStyle = FormBorderStyle.None; StartPosition = FormStartPosition.CenterScreen; AutoScaleMode = AutoScaleMode.None; ClientSize = new Size((int)(WW * Theme.Z), (int)(HH * Theme.Z));
        SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true);
        string fi = Path.Combine(dir, "goggles", "frog.ico"), own = Path.Combine(dir, "goggles", "home.ico"); try { Icon = new Icon(File.Exists(own) ? own : fi); } catch { }
        try {   // where he left it, if that is still on a screen
            var q = File.ReadAllText(PosFile).Split(','); var p = new Point(int.Parse(q[0]), int.Parse(q[1]));
            foreach (var sc in Screen.AllScreens) if (sc.WorkingArea.Contains(new Rectangle(p, new Size(120, 30)))) { StartPosition = FormStartPosition.Manual; Location = p; }
        } catch { }
        havePlug = plug.Load(Path.Combine(dir, "goggles", "plug.json"));
        // which lights: goggles\home_lights.txt, three lines of NAME|ID|ADDRESS. Private, so never in the repo
        lamps = new Lamp[3]; var ll = new string[0]; try { ll = File.ReadAllLines(Path.Combine(dir, "goggles", "home_lights.txt")); } catch { }
        for (int i = 0, k = 0; i < 3; i++) { lamps[i] = new Lamp { Name = NAME[i + 1], Id = "-", Ip = "0.0.0.0" }; while (k < ll.Length) { var a = ll[k++].Split('|'); if (a.Length < 3) continue; lamps[i].Name = NAME[i + 1] = a[0].Trim(); lamps[i].Id = a[1].Trim(); lamps[i].Ip = a[2].Trim(); break; } }
        var t = Environment.GetEnvironmentVariable("FR0G_HOME_TEST"); if (t != null) { var a = t.Split(','); plug.Ip = a[0]; lamps[0].Ip = a[1]; lamps[1].Ip = a[2]; lamps[2].Ip = a[3]; }
        for (int i = 0; i < rain.Length; i++) rain[i] = -rnd.Next(12);
        tick.Interval = 4000; tick.Tick += (a, b) => Look(); anim.Interval = 33; anim.Tick += (a, b) => Step(); Shown += (a, b) => { Look(); tick.Start(); anim.Start(); };
        FormClosing += (a, b) => { try { if (WindowState == FormWindowState.Normal) File.WriteAllText(PosFile, Left + "," + Top); } catch { } };
    }
    string PosFile { get { return Path.Combine(dir, "goggles", "home_pos.txt"); } }
    protected override void OnHandleCreated(EventArgs e) { base.OnHandleCreated(e); try { int round = 2; DwmSetWindowAttribute(Handle, 33, ref round, 4); } catch { } }
    bool On(int i) { return i == 0 ? plug.On : lamps[i - 1].On; }
    void Step() {   // the switches slide, the lamp of whatever is working breathes, and the code comes down behind the name
        if (WindowState == FormWindowState.Minimized) return;
        bool any = false; frame++;
        for (int i = 0; i < 4; i++) { float to = (busy[i] && said[i] ? want[i] : known[i] && On(i)) ? 1 : 0; if (Math.Abs(knob[i] - to) > .004f) { knob[i] += (to - knob[i]) * .3f; any = true; } else knob[i] = to; any |= busy[i] && said[i]; }
        if (any) Invalidate(); else if (frame % 4 == 0) Invalidate(new Rectangle(0, 0, Width, (int)(30 * Theme.Z)));
        if (frame % 4 == 0) for (int i = 0; i < rain.Length; i++) if (++rain[i] > 6) rain[i] = -rnd.Next(14);
    }
    void Add(string id, float x, float y, float w, float h, Action f, int dragRow = -1) { float z = Theme.Z; hits.Add(new Hit { Id = id, R = new RectangleF(x * z, y * z, w * z, h * z), Do = f, Drag = dragRow }); }
    Hit At(Point p) { for (int i = hits.Count - 1; i >= 0; i--) if (hits[i].R.Contains(p)) return hits[i]; return null; }
    protected override void OnPaint(PaintEventArgs e) {
        var g = e.Graphics; float z = Theme.Z; g.Clear(Theme.Back); g.SmoothingMode = SmoothingMode.AntiAlias; g.TextRenderingHint = TextRenderingHint.ClearTypeGridFit; g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.PixelOffsetMode = PixelOffsetMode.HighQuality; hits.Clear();
        Action<string, Font, Color, float, float> T = (t, f, c, x, y) => TextRenderer.DrawText(g, t, f, new Point((int)(x * z), (int)(y * z)), c, TextFormatFlags.NoPadding | TextFormatFlags.NoPrefix);
        Func<string, Font, float> W = (t, f) => TextRenderer.MeasureText(g, t, f, new Size(9999, 99), TextFormatFlags.NoPadding | TextFormatFlags.NoPrefix).Width / z;
        // the name, and the code behind it
        const string S = "0123456789ABCDEFZ<>*+-=:/|";
        for (int i = 0; i < rain.Length; i++) for (int k = 0; k < 3; k++) { int q = rain[i] - k; if (q < 0 || q > 1) continue; T(S[(i * 7 + rain[i] * 5 + k) % S.Length].ToString(), fSmall, Theme.Mix(Theme.Back, Theme.Green, k == 0 ? .34f : .20f - .07f * k), 70 + i * 7.5f, 3 + q * 12); }
        T("fr0g", fTitle, Theme.White, 12, 8); T("HOME", fTitle, Theme.Green, 12 + W("fr0g", fTitle) + 5, 8);
        for (int k = 0; k < 2; k++) { string id = k == 0 ? "min" : "x"; float x = k == 0 ? 248 : 272; using (var b = new SolidBrush(over == id ? k == 0 ? Theme.Line : Color.FromArgb(150, 30, 34) : Theme.Back)) g.FillRectangle(b, x * z, 4 * z, 22 * z, 22 * z); using (var p = new Pen(over == id ? Theme.White : Theme.Soft, 1.4f * z)) { float a = (x + 7) * z, b2 = (x + 15) * z, u = 11 * z, d = 19 * z; if (k == 0) g.DrawLine(p, a, 15 * z, b2, 15 * z); else { g.DrawLine(p, a, u, b2, d); g.DrawLine(p, a, d, b2, u); } } }
        Add("min", 248, 0, 24, 30, () => WindowState = FormWindowState.Minimized); Add("x", 272, 0, 28, 30, Close);
        using (var p = new Pen(Theme.Line, z)) { g.DrawLine(p, 0, 30.5f * z, Width, 30.5f * z); g.DrawLine(p, 12 * z, 78 * z, Width - 12 * z, 78 * z); g.DrawLine(p, 12 * z, 128 * z, Width - 12 * z, 128 * z); g.DrawLine(p, 12 * z, 178 * z, Width - 12 * z, 178 * z); g.DrawLine(p, 0, 228.5f * z, Width, 228.5f * z); }
        for (int n = 0; n < 4; n++) {
            int i = n; float y = Y[i], my = y + (i == 0 ? 21 : 13), kn = knob[i]; bool work = busy[i] && said[i], o = known[i] && On(i);
            var lit = i > 0 && o && col[i] >= 0 ? Color.FromArgb(255, Color.FromArgb((int)CS[col[i]][0])) : Theme.Green;
            // its lamp
            bool gone = i > 0 && !known[i] && miss[i] > 2; float pulse = work ? .5f + .5f * (float)Math.Sin(frame * .35) : 1; var lamp = gone && !work ? Theme.Line : !known[i] && !work ? Theme.Yellow : work ? Theme.Yellow : Theme.Mix(Theme.Line, lit, kn);
            if (o || work) using (var b = new SolidBrush(Color.FromArgb((int)(60 * pulse * (work ? 1 : kn)), lamp))) g.FillEllipse(b, 9 * z, (my - 7) * z, 14 * z, 14 * z);
            using (var b = new SolidBrush(work ? Theme.Mix(Theme.Line, lamp, pulse) : lamp)) g.FillEllipse(b, 12.5f * z, (my - 3.5f) * z, 7 * z, 7 * z);
            T(NAME[i], fName, Theme.Mix(Theme.Soft, Theme.White, kn), 30, my - 8);
            string st = gone ? "no power" : !known[i] ? "..." : !o ? "off" : i == 0 ? plug.Watt >= 0 ? plug.Watt.ToString("0") + " W" : "on" : val[i] + "%";
            T(st, fSmall, gone ? Theme.Dim : !known[i] ? Theme.Yellow : o ? Theme.Green : Theme.Dim, 240 - W(st, fSmall), my - 6);
            // the switch
            var r = new RectangleF(250 * z, (my - 9) * z, 36 * z, 18 * z); bool hot = over == "sw" + i;
            using (var p = Theme.Pill(r)) { using (var b = new SolidBrush(Theme.Mix(Color.FromArgb(18, 28, 21), Color.FromArgb(24, 120, 48), kn))) g.FillPath(b, p); using (var q = new Pen(hot ? Theme.Green : Theme.Mix(Theme.Dim, Theme.Green, kn), (hot ? 1.6f : 1) * z)) g.DrawPath(q, p); }
            using (var b = new SolidBrush(Theme.Mix(Theme.Soft, Color.FromArgb(200, 255, 212), kn))) g.FillEllipse(b, (253 + 18 * kn) * z, (my - 6) * z, 12 * z, 12 * z);
            Add("sw" + i, 244, my - 13, 48, 26, () => { bool up = busy[i] && said[i] ? !want[i] : !(known[i] && On(i)); if (i == 0) Goggles(up); else { want[i] = up; Light(i, l => l.Power(up), up ? "on" : "off"); } });
            if (i == 0) continue;
            // how bright, and which colour
            float sx = 30, sw = 126, sy = y + 34, v = val[i] / 100f;
            using (var q = new Pen(Theme.Line, 3 * z) { StartCap = LineCap.Round, EndCap = LineCap.Round }) g.DrawLine(q, sx * z, sy * z, (sx + sw) * z, sy * z);
            using (var q = new Pen(Theme.Mix(Theme.Dim, lit, kn), 3 * z) { StartCap = LineCap.Round, EndCap = LineCap.Round }) g.DrawLine(q, sx * z, sy * z, (sx + sw * v) * z, sy * z);
            float kr = drag == i || over == "dim" + i ? 6 : 4.5f; using (var b = new SolidBrush(Theme.Mix(Theme.Soft, Theme.White, kn))) g.FillEllipse(b, (sx + sw * v - kr) * z, (sy - kr) * z, 2 * kr * z, 2 * kr * z);
            Add("dim" + i, sx - 6, sy - 10, sw + 12, 20, null, i);
            for (int m = 0; m < CS.Length; m++) {
                int k = m; float cx = 180 + k * 15; bool sel = o && col[i] == k, ho = over == "c" + i + k; float cr = ho ? 6 : 4.8f; var c = Color.FromArgb(255, Color.FromArgb((int)CS[k][0]));
                using (var b = new SolidBrush(Theme.Mix(Theme.Mix(Theme.Back, c, .55f), c, ho || sel ? 1 : kn))) g.FillEllipse(b, (cx - cr) * z, (sy - cr) * z, 2 * cr * z, 2 * cr * z);
                if (sel) using (var q = new Pen(Theme.White, 1.2f * z)) g.DrawEllipse(q, (cx - 7) * z, (sy - 7) * z, 14 * z, 14 * z);
                Add("c" + i + k, cx - 7.5f, sy - 9, 15, 18, () => { var cc = CS[k]; col[i] = k; want[i] = true; Light(i, l => l.Look((bool)cc[1], (bool)cc[1] ? (int)cc[2] : 0, (bool)cc[1] ? 0 : (int)cc[2], 100, val[i]), "colour"); });
            }
        }
        // what is going on, and all the lights at once
        int w = -1; for (int i = 0; i < 4 && w < 0; i++) if (busy[i] && said[i]) w = i; for (int i = 0; i < 4 && w < 0; i++) if (wrong[i]) w = i;
        string line = w < 0 ? note[0] : note[w]; var ink = w < 0 ? Theme.Dim : wrong[w] && !busy[w] ? Theme.Red : Theme.Yellow;
        TextRenderer.DrawText(g, line, fSmall, new Rectangle((int)(12 * z), (int)(234 * z), (int)(184 * z), (int)(17 * z)), ink, TextFormatFlags.NoPadding | TextFormatFlags.NoPrefix | TextFormatFlags.EndEllipsis | TextFormatFlags.VerticalCenter);
        { var r = new RectangleF(204 * z, 234 * z, 84 * z, 17 * z); bool hot = over == "all"; using (var p = Theme.Pill(r)) { if (hot) using (var b = new SolidBrush(Color.FromArgb(18, 60, 28))) g.FillPath(b, p); using (var q = new Pen(hot ? Theme.Green : Theme.Dim, z)) g.DrawPath(q, p); } TextRenderer.DrawText(g, "LIGHTS OFF", fSmall, Rectangle.Round(r), hot ? Theme.Green : Theme.Soft, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPadding); }
        Add("all", 200, 230, 92, 26, () => { for (int q = 1; q < 4; q++) { if (miss[q] > 2) continue; want[q] = false; Light(q, l => l.Power(false), "off"); } }); Add("note", 0, 230, 198, 26, null);
        using (var p = new Pen(Theme.Line)) { g.PixelOffsetMode = PixelOffsetMode.Default; g.DrawRectangle(p, 0, 0, Width - 1, Height - 1); }
    }
    void Slide_(int x) { val[drag] = Math.Max(1, Math.Min(100, (int)Math.Round((x / Theme.Z - 30) / 1.26f))); Invalidate(); }
    protected override void OnMouseMove(MouseEventArgs e) {
        if (drag > 0) { Slide_(e.X); return; }
        if (moving) { var p = PointToScreen(e.Location); Location = new Point(p.X - grab.X, p.Y - grab.Y); return; }
        var h = At(e.Location); string id = h == null ? "" : h.Id; if (id != over) { over = id; Cursor = id == "" || id == "note" ? Cursors.Default : Cursors.Hand; Invalidate(); string t = id == "note" ? note[0] + (wrong[1] ? "\n" + note[1] : "") + (wrong[2] ? "\n" + note[2] : "") + (wrong[3] ? "\n" + note[3] : "") : ""; if (t != tipped) tip.SetToolTip(this, tipped = t); }
    }
    protected override void OnMouseLeave(EventArgs e) { over = ""; Invalidate(); base.OnMouseLeave(e); }
    protected override void OnMouseDown(MouseEventArgs e) { if (e.Button != MouseButtons.Left) return; var h = At(e.Location); if (h != null && h.Drag > 0) { drag = h.Drag; Slide_(e.X); } else if (h == null || h.Id == "note") { moving = true; grab = e.Location; } }
    protected override void OnMouseUp(MouseEventArgs e) {
        if (e.Button != MouseButtons.Left) return;
        if (moving) { moving = false; return; }
        if (drag > 0) { int i = drag, v = val[i]; drag = -1; want[i] = true; Light(i, l => l.Look(l.White, l.Cool, l.Hue, l.Sat, v), v + "%"); return; }
        var h = At(e.Location); if (h != null && h.Do != null) h.Do();
    }
    static int Nearest(Lamp l) {   // which of the dots is it on now?
        if (l.White) return l.Cool < 50 ? 0 : 1;
        int best = -1, off = 14; for (int k = 2; k < CS.Length; k++) { int d = Math.Abs(l.Hue - (int)CS[k][2]); d = Math.Min(d, 360 - d); if (d < off) { off = d; best = k; } }
        return l.Sat > 60 ? best : -1;
    }
    void Paint_(int i, string say, bool bad = false) {
        if (i > 0 && known[i] && !busy[i] && drag != i) { val[i] = lamps[i - 1].Bright; col[i] = Nearest(lamps[i - 1]); }
        if (say != null) note[i] = say; if (!busy[i]) wrong[i] = bad; Invalidate();
    }
    void Ui(Action a) { try { if (IsHandleCreated && !IsDisposed) BeginInvoke(a); } catch (InvalidOperationException) { } }
    void Work(int i, string say, Func<string> job) {   // in the background: the window never hangs, and one thing at a time for each device
        if (busy[i]) return;
        busy[i] = true; said[i] = say != null; if (say != null) { Paint_(i, NAME[i].ToLower() + ": " + say + "..."); Log(NAME[i] + ": " + say); }
        var t = new Thread(() => {
            string r = null; bool bad = false;
            try { r = job(); known[i] = true; miss[i] = 0; } catch (Exception e) { miss[i]++; bad = say != null || miss[i] > 2; if (bad) { known[i] = false; r = NAME[i].ToLower() + ": " + e.Message + (say != null ? ", click again" : ""); if (say == null && i > 0) { bad = false; r = ""; } } }   // a light that is off at the wall is not a fault
            if (say != null || bad) Log((i == 0 ? "goggles" : lamps[i - 1].Name) + " -> " + (bad ? r : i == 0 ? plug.On ? "on" : "off" : lamps[i - 1].On ? "on" : "off"));
            Ui(() => { busy[i] = said[i] = false; Paint_(i, r, bad); });
        }); t.IsBackground = true; t.Start();
    }
    void Look() {
        if (WindowState == FormWindowState.Minimized) return;
        if (!havePlug) { if (!(havePlug = plug.Load(Path.Combine(dir, "goggles", "plug.json")))) Paint_(0, "run PLUG_LOGIN.bat once", true); }
        if (havePlug && !busy[0]) Work(0, null, () => { try { plug.Read(); } catch { if (miss[0] == 3 && plug.Search()) plug.Read(); else throw; } return plug.On ? plug.Watt >= 0 && plug.Watt < 6 ? "on, but hardly any draw" : "goggles are on" : "goggles are off"; });
        for (int q = 1; q < 4; q++) { int i = q; var l = lamps[i - 1]; if (busy[i] || drag == i) continue; Work(i, null, () => { try { l.Read(); } catch { if (!looked || miss[i] % 8 == 7) { looked = true; Lamp.Search(lamps); l.Read(); } else throw; } return ""; }); }
    }
    void Light(int i, Action<Lamp> f, string say) { if (busy[i]) { var t = new System.Windows.Forms.Timer { Interval = 150 }; int n = 0; t.Tick += (a, b) => { if (busy[i] && ++n < 40) return; t.Stop(); t.Dispose(); if (!busy[i]) Work(i, say, () => { f(lamps[i - 1]); return ""; }); }; t.Start(); return; } Work(i, say, () => { f(lamps[i - 1]); return ""; }); }
    string Safe() {   // the goggles close their recording first. "" = fine, else why not
        string key = Environment.GetEnvironmentVariable("FR0G_HOME_KEY") ?? Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".ssh", "goggles_key"), sh = Path.Combine(dir, "goggles", "safe_off.sh"), ip = "0.0.0.0";
        try { var s = File.ReadAllText(Path.Combine(dir, "goggles", "goggles_ip.txt")).Trim(); if (Regex.IsMatch(s, "^[0-9.]+$")) ip = s; } catch { }
        if (!File.Exists(key) || !File.Exists(sh)) return "I can't check their recording from this PC";
        var p = new Process(); p.StartInfo = new ProcessStartInfo(Environment.GetEnvironmentVariable("FR0G_HOME_SSH") ?? "ssh", "-i \"" + key + "\" -o HostKeyAlgorithms=+ssh-rsa -o IdentitiesOnly=yes -o BatchMode=yes -o ConnectTimeout=6 -o ServerAliveInterval=5 -o ServerAliveCountMax=3 -o HostKeyAlias=fr0g-goggles -o StrictHostKeyChecking=accept-new -o LogLevel=ERROR root@" + ip + " \"sh -s\"") { UseShellExecute = false, CreateNoWindow = true, RedirectStandardInput = true, RedirectStandardOutput = true, RedirectStandardError = true };
        var o = new StringBuilder(); p.OutputDataReceived += (a, e) => { lock (o) o.Append(e.Data).Append('\n'); }; p.ErrorDataReceived += (a, e) => { };
        try { p.Start(); } catch { return "I can't check their recording from this PC"; }
        p.BeginOutputReadLine(); p.BeginErrorReadLine();
        try { var b = Encoding.ASCII.GetBytes(File.ReadAllText(sh).Replace("\r", "")); p.StandardInput.BaseStream.Write(b, 0, b.Length); p.StandardInput.BaseStream.Flush(); p.StandardInput.Close(); } catch (IOException) { }
        if (!p.WaitForExit(50000)) { try { p.Kill(); } catch { } return "they took too long to close their recording"; }
        p.WaitForExit(); string r; lock (o) r = o.ToString();
        return Regex.IsMatch(r, "^SAFE", RegexOptions.Multiline) ? "" : r.Contains("NOT SAFE") ? "they're still writing a recording" : "they aren't answering, so I can't tell if they're recording";
    }
    void Goggles(bool up) {
        if (busy[0]) { var t = new System.Windows.Forms.Timer { Interval = 150 }; int n = 0; t.Tick += (a, b) => { if (busy[0] && ++n < 60) return; t.Stop(); t.Dispose(); if (!busy[0]) Goggles(up); }; t.Start(); return; }
        if (up) { want[0] = true; Work(0, "on", () => { plug.Set(true); return "starting, about 30 s"; }); return; }
        if (known[0] && !plug.On) { Paint_(0, "goggles are off"); return; }
        busy[0] = said[0] = true; want[0] = false; Paint_(0, "saving the recording...");
        var th = new Thread(() => {
            string why = Safe(); Log("before turning off: " + (why == "" ? "safe" : why));
            Ui(() => {
                busy[0] = said[0] = false;
                if (why != "" && MessageBox.Show(this, "Careful: " + why + ".\n\nCutting the power while they're recording can damage the file or the card.\n\nTurn them off anyway?", "fr0g HOME", MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.Yes) { Paint_(0, "left on"); return; }
                want[0] = false; Work(0, "off", () => { plug.Set(false); return "goggles are off"; });
            });
        }); th.IsBackground = true; th.Start();
    }
    public static void Start(string dir) {
        logFile = Path.Combine(dir, "goggles", "home_log.txt"); Log("started, " + Environment.OSVersion + ", .NET " + Environment.Version);
        Application.ThreadException += (a, e) => { Log("ERROR " + e.Exception); MessageBox.Show("Something went wrong:\n\n" + e.Exception.Message + "\n\nIt's in goggles\\home_log.txt. Tell Claude.", "fr0g HOME"); };
        bool first; using (var one = new Mutex(true, "fr0g_HOME_window", out first)) {
            if (!first) { Log("was open already"); MessageBox.Show("It's already open. Look in the taskbar.", "fr0g HOME"); return; }
            try { Shortcut.Use(dir, Log); } catch (Exception e) { Log("shortcut: " + e.Message); }
            try { Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false); } catch (InvalidOperationException) { }
            try { var h = new Home(dir); h.Shown += (a, b) => { Log("window is up"); h.Activate(); }; Application.Run(h); Log("closed"); } catch (Exception e) { Log("ERROR " + e); throw; }
        }
    }
    [STAThread] static void Main(string[] a) { Start(a.Length > 0 ? a[0] : AppDomain.CurrentDomain.BaseDirectory); }
}
