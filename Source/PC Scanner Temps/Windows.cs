using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Net;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

static class Look {
    public static readonly Color Back = Color.FromArgb(20, 21, 26), Card = Color.FromArgb(33, 35, 43), Ink = Color.FromArgb(240, 241, 245), Grey = Color.FromArgb(158, 162, 176),
        Orange = Color.FromArgb(255, 140, 30), Green = Color.FromArgb(76, 200, 120), Red = Color.FromArgb(255, 90, 80);

    public static Color Heat(double t) { return t < 0 ? Grey : t < 70 ? Green : t < 85 ? Orange : Red; }

    public static Button MakeButton(string text, bool main) {
        Button b = new Button { Text = text, FlatStyle = FlatStyle.Flat, AutoSize = false, Height = 38, Font = new Font("Segoe UI", 10f, FontStyle.Bold), BackColor = main ? Orange : Card, ForeColor = main ? Color.FromArgb(25, 15, 0) : Ink, UseVisualStyleBackColor = false, Cursor = Cursors.Hand };
        b.FlatAppearance.BorderSize = 0;
        return b;
    }

    public static Icon MakeIcon() {
        using (Bitmap p = new Bitmap(32, 32)) {
            using (Graphics g = Graphics.FromImage(p)) {
                g.SmoothingMode = SmoothingMode.AntiAlias;
                using (Pen pen = new Pen(Orange, 4)) { g.DrawArc(pen, 3, 5, 26, 26, 180, 180); g.DrawLine(pen, 16, 18, 23, 10); }
                using (SolidBrush b = new SolidBrush(Orange)) g.FillEllipse(b, 12, 14, 8, 8);
            }
            return Icon.FromHandle(p.GetHicon());
        }
    }
}

class MainWindow : Form {
    readonly TempView view = new TempView { Dock = DockStyle.Fill };
    readonly Label status = new Label { ForeColor = Look.Grey, Font = new Font("Segoe UI", 9.5f), AutoEllipsis = true, TextAlign = ContentAlignment.MiddleLeft };
    readonly Button turnOn = Look.MakeButton("Turn on", true);
    readonly LinkLabel turnOff = new LinkLabel { Text = "Turn off", LinkColor = Look.Grey, ActiveLinkColor = Look.Ink, Font = new Font("Segoe UI", 9.5f), AutoSize = true, LinkBehavior = LinkBehavior.HoverUnderline };
    readonly System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer { Interval = 1000 };
    bool on, asking; // reading already, and a question is open
    readonly Panel bottom = new Panel { Dock = DockStyle.Bottom, Height = 66, BackColor = Look.Back };

    public MainWindow() {
        AutoScaleMode = AutoScaleMode.Dpi;
        Text = Program.Name;
        BackColor = Look.Back;
        ClientSize = new Size(470, 600);
        MinimumSize = new Size(420, 420);
        StartPosition = FormStartPosition.CenterScreen;
        try { Icon = Look.MakeIcon(); } catch (Exception) { }
        bottom.Controls.AddRange(new Control[] { status, turnOn, turnOff });
        Controls.Add(view);
        Controls.Add(bottom);
        bottom.Resize += delegate { Place(); };
        turnOn.Click += delegate { Start("-setup"); };
        turnOff.Click += delegate {
            asking = true;
            if (MessageBox.Show(this, "Stop reading the real temperatures and remove the part that does it?\n\nThe PawnIO driver stays, because other programs may use it. You can remove it in Windows Settings > Apps.", Program.Name, MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes) Start("-remove");
            asking = false;
        };
        timer.Tick += delegate { Fresh(); };
        timer.Start();
        Fresh();
        Place();
        // The reading doesn't need this window. So once it's on, this is only a quick look: it opens next to the
        // clock, isn't on the taskbar, and goes away when you click somewhere else.
        if (on) {
            ShowInTaskbar = false;
            MinimizeBox = MaximizeBox = false;
            TopMost = true;
            StartPosition = FormStartPosition.Manual;
            Rectangle area = Screen.FromPoint(Cursor.Position).WorkingArea;
            Location = new Point(area.Right - Width - 12, Math.Max(area.Top, area.Bottom - Height - 12));
        }
        Shown += delegate { Activate(); };
        Resize += delegate { if (WindowState == FormWindowState.Minimized && on) Close(); };
        Deactivate += delegate { if (on && !asking) Close(); };
    }

    void Place() {
        int w = bottom.ClientSize.Width, h = bottom.ClientSize.Height, m = Font.Height;
        turnOn.Width = m * 11; turnOn.Height = h - m * 2;
        turnOn.Location = new Point(w - turnOn.Width - m, (h - turnOn.Height) / 2);
        turnOff.Location = new Point(w - turnOff.Width - m, (h - turnOff.Height) / 2);
        int right = turnOn.Visible ? turnOn.Left : turnOff.Left;
        status.SetBounds(m, 0, right - m * 2, h);
    }

    // The copy that runs is the one in Program Files. After an update of PC Scanner this one can be newer.
    static bool Newer() {
        try {
            string there = Path.Combine(Program.Home, Path.GetFileName(Assembly.GetExecutingAssembly().Location));
            return File.Exists(there) && new Version(FileVersionInfo.GetVersionInfo(there).FileVersion) < Assembly.GetExecutingAssembly().GetName().Version;
        } catch (Exception) { return false; }
    }

    void Fresh() {
        Reading r = Shared.Read();
        view.Set(r);
        on = r != null;
        bool newer = r != null && Newer();
        if (r == null) status.Text = Directory.Exists(Program.Home) ? "It's set up, but not running. Turning it on again fixes that." : "Not turned on yet. Windows will ask for permission once.";
        else if (newer) status.Text = "There's a newer version of this. Windows will ask for permission.";
        else status.Text = r.Cpu > 0 ? "On, and it runs by itself. You can close this." : "On, but this PC doesn't give any CPU temperature.";
        turnOn.Text = newer ? "Update" : "Turn on";
        turnOn.Visible = r == null || newer;
        turnOff.Visible = !turnOn.Visible;
        Place();
    }

    void Start(string what) {
        try { using (Process.Start(new ProcessStartInfo(Assembly.GetExecutingAssembly().Location, what) { Verb = "runas", UseShellExecute = true })) { } }
        catch (System.ComponentModel.Win32Exception) { status.Text = "Nothing was changed, because Windows didn't get permission."; }
    }
}

// Two big numbers, and a list of everything below them
class TempView : ScrollableControl {
    Reading r;
    readonly Font big = new Font("Segoe UI", 30f, FontStyle.Bold), head = new Font("Segoe UI", 10f, FontStyle.Bold), text = new Font("Segoe UI", 9.5f), small = new Font("Segoe UI", 8.5f);

    public TempView() { DoubleBuffered = true; ResizeRedraw = true; AutoScroll = true; BackColor = Look.Back; }

    public void Set(Reading reading) {
        r = reading;
        Invalidate();
    }

    static string Both(double t) { return t.ToString("0") + "°C   " + (t * 1.8 + 32).ToString("0") + "°F"; }

    protected override void OnPaint(PaintEventArgs e) {
        Graphics g = e.Graphics;
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;
        g.TranslateTransform(AutoScrollPosition.X, AutoScrollPosition.Y);
        int m = Font.Height, w = ClientSize.Width, wide = (w - m * 3) / 2, y = m, tall = head.Height + big.Height + small.Height * 2 + m;
        CardOf(g, new Rectangle(m, y, wide, tall), "CPU", r == null ? -1 : r.Cpu, r == null ? "not on yet" : r.Cpu > 0 ? "from " + r.How : "no sensor found");
        CardOf(g, new Rectangle(m * 2 + wide, y, wide, tall), "GRAPHICS CARD", r == null ? -1 : r.Gpu, r == null ? "not on yet" : r.Gpu > 0 ? "from the card's own sensor" : "no sensor found");
        y += tall + m;
        if (r == null) {
            using (SolidBrush b = new SolidBrush(Look.Grey))
                g.DrawString("This reads the real sensors in your PC, and PC Scanner shows them on your Flipper.\n\nTurning it on:\n  •  copies it to Program Files, so nothing else can change it\n  •  gets the free PawnIO driver from its official page. Windows needs a driver to reach the CPU's sensor.\n  •  starts it together with Windows\n\nYou can turn it off again here.", text, b, new RectangleF(m, y, w - m * 2, ClientSize.Height));
            Size none = new Size(0, y + text.Height * 13);
            if (AutoScrollMinSize != none) AutoScrollMinSize = none;
            return;
        }
        string part = null;
        int line = text.Height + 7;
        using (SolidBrush ink = new SolidBrush(Look.Ink), grey = new SolidBrush(Look.Grey), orange = new SolidBrush(Look.Orange))
        using (Pen rule = new Pen(Color.FromArgb(44, 46, 56)))
        using (StringFormat right = new StringFormat { Alignment = StringAlignment.Far, FormatFlags = StringFormatFlags.NoWrap }, left = new StringFormat { Trimming = StringTrimming.EllipsisCharacter, FormatFlags = StringFormatFlags.NoWrap })
            foreach (Row x in r.Rows) {
                if (x.Part != part) {
                    if (part != null) y += m / 2;
                    part = x.Part;
                    g.DrawString(part, head, orange, new RectangleF(m, y, w - m * 2, head.Height + 2), left);
                    y += head.Height + 6;
                }
                g.DrawLine(rule, m, y - 2, w - m, y - 2);
                g.DrawString(x.Name, text, grey, new RectangleF(m, y, w - m * 2 - text.Height * 8, line), left);
                g.DrawString(Both(x.Value), text, ink, new RectangleF(m, y, w - m * 2, line), right);
                y += line;
            }
        Size need = new Size(0, y + m);
        if (AutoScrollMinSize != need) AutoScrollMinSize = need;
    }

    void CardOf(Graphics g, Rectangle at, string name, double t, string from) {
        int c = 14, p = at.Height / 10;
        using (GraphicsPath path = new GraphicsPath()) {
            path.AddArc(at.X, at.Y, c, c, 180, 90); path.AddArc(at.Right - c, at.Y, c, c, 270, 90);
            path.AddArc(at.Right - c, at.Bottom - c, c, c, 0, 90); path.AddArc(at.X, at.Bottom - c, c, c, 90, 90);
            path.CloseFigure();
            using (SolidBrush b = new SolidBrush(Look.Card)) g.FillPath(b, path);
        }
        using (SolidBrush grey = new SolidBrush(Look.Grey), hot = new SolidBrush(Look.Heat(t))) {
            g.DrawString(name, head, grey, at.X + p, at.Y + p);
            string n = t > 0 ? t.ToString("0") + "°C" : "--";
            g.DrawString(n, big, hot, at.X + p - 6, at.Y + p + head.Height - 2);
            if (t > 0) {
                float x = at.X + p - 6 + g.MeasureString(n, big).Width;
                string f = (t * 1.8 + 32).ToString("0") + "°F";
                if (x + g.MeasureString(f, head).Width < at.Right) g.DrawString(f, head, grey, x, at.Y + p + head.Height + big.Height - head.Height * 2.1f);
            }
            g.DrawString(from, small, grey, new RectangleF(at.X + p, at.Y + p + head.Height + big.Height - 4, at.Width - p * 2, small.Height * 2 + 2));
        }
    }
}

// Runs with admin rights, only for as long as this takes
class SetupWindow : Form {
    const string DriverUrl = "https://github.com/namazso/PawnIO.Setup/releases/download/2.2.0/PawnIO_setup.exe";
    const string DriverSum = "1f519a22e47187f70a1379a48ca604981c4fcf694f4e65b734aaa74a9fba3032";
    public bool Worked;
    readonly bool remove;
    readonly Label said = new Label { ForeColor = Look.Ink, Font = new Font("Segoe UI", 10f) };
    readonly ProgressBar bar = new ProgressBar { Style = ProgressBarStyle.Marquee, Height = 8, Dock = DockStyle.Bottom };
    readonly Button close = Look.MakeButton("Close", true);

    public SetupWindow(bool remove) {
        this.remove = remove;
        AutoScaleMode = AutoScaleMode.Dpi;
        Text = Program.Name;
        BackColor = Look.Back;
        ClientSize = new Size(460, 250);
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MaximizeBox = MinimizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        try { Icon = Look.MakeIcon(); } catch (Exception) { }
        said.SetBounds(20, 18, 420, 160);
        close.SetBounds(320, 188, 120, 38);
        close.Visible = false;
        close.Click += delegate { Close(); };
        Controls.AddRange(new Control[] { said, close, bar });
        Shown += delegate { new Thread(Work) { IsBackground = true }.Start(); };
        FormClosing += delegate(object s, FormClosingEventArgs e) { if (!close.Visible && !Worked && e.CloseReason == CloseReason.UserClosing) e.Cancel = true; };
    }

    void Say(string text) { BeginInvoke((Action)delegate { said.Text += (said.Text == "" ? "" : "\n") + text; }); }
    void Done() { BeginInvoke((Action)delegate { bar.Visible = false; close.Visible = true; close.Focus(); }); }

    void Work() {
        try {
            Say(remove ? "Stopping it..." : "Copying it to Program Files...");
            Stop();
            if (remove) {
                Tool("schtasks.exe", "/Delete /F /TN \"" + Program.Name + "\"");
                if (Directory.Exists(Program.Home)) Directory.Delete(Program.Home, true);
                Say("Done. It's gone.");
            } else {
                Copy();
                if (!DriverThere()) {
                    Say("Getting the PawnIO driver from its official page...");
                    Driver();
                }
                Say("Starting it...");
                Task();
                Reading r = null;
                for (int i = 0; i < 60 && (r == null || r.Cpu <= 0); i++) { Thread.Sleep(500); r = Shared.Read(); }
                if (r == null) throw new Exception("It didn't start. There may be a reason in " + Path.Combine(Program.Home, "log.txt"));
                Say(r.Cpu > 0 ? "\nIt works! Your CPU is at " + r.Cpu.ToString("0") + "°C (" + (r.Cpu * 1.8 + 32).ToString("0") + "°F),\nread from " + r.How + "." : "\nIt's running, but it can't find a CPU temperature on this PC.\nRestarting the PC can help if the driver is new.");
            }
            Worked = true;
            BeginInvoke((Action)delegate { bar.Visible = false; close.Visible = true; });
            for (int i = 10; i > 0 && !IsDisposed; i--) { int left = i; BeginInvoke((Action)delegate { close.Text = "Close (" + left + ")"; }); Thread.Sleep(1000); }
            BeginInvoke((Action)Close);
            return;
        } catch (Exception e) { Say("\nThat didn't work: " + e.Message); }
        Done();
    }

    static int Tool(string file, string args) {
        if (!Path.IsPathRooted(file)) file = Path.Combine(Environment.SystemDirectory, file);
        using (Process p = Process.Start(new ProcessStartInfo(file, args) { UseShellExecute = false, CreateNoWindow = true })) {
            if (!p.WaitForExit(180000)) { try { p.Kill(); } catch (Exception) { } throw new Exception(Path.GetFileName(file) + " took too long"); }
            return p.ExitCode;
        }
    }

    static void Stop() {
        Tool("schtasks.exe", "/End /TN \"" + Program.Name + "\"");
        string mine = Path.Combine(Program.Home, "");
        for (int i = 0; i < 20; i++) {
            bool any = false;
            foreach (Process p in Process.GetProcessesByName(Path.GetFileNameWithoutExtension(Assembly.GetExecutingAssembly().Location)))
                using (p) try {
                    if (p.Id == Process.GetCurrentProcess().Id || !p.MainModule.FileName.StartsWith(mine + "\\", StringComparison.OrdinalIgnoreCase)) continue;
                    any = true;
                    p.Kill();
                } catch (Exception) { }
            if (!any) return;
            Thread.Sleep(250);
        }
    }

    static void Copy() {
        string from = Program.Here;
        if (string.Equals(from.TrimEnd('\\'), Program.Home.TrimEnd('\\'), StringComparison.OrdinalIgnoreCase)) return;
        Directory.CreateDirectory(Program.Home);
        foreach (string f in Directory.GetFiles(from)) {
            string kind = Path.GetExtension(f).ToLowerInvariant();
            if (kind == ".dll" || kind == ".exe" || kind == ".config" || kind == ".txt") File.Copy(f, Path.Combine(Program.Home, Path.GetFileName(f)), true);
        }
    }

    static bool DriverThere() {
        foreach (RegistryView v in new[] { RegistryView.Registry64, RegistryView.Registry32 })
            using (RegistryKey root = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, v))
            using (RegistryKey k = root.OpenSubKey(@"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\PawnIO"))
                if (k != null) return true;
        return false;
    }

    void Driver() {
        // Into Program Files, where nothing can swap it between the check and the start
        string file = Path.Combine(Program.Home, "PawnIO_setup.exe");
        try {
            ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
            using (WebClient c = new WebClient()) c.DownloadFile(DriverUrl, file);
            string sum;
            using (SHA256 sha = SHA256.Create()) using (FileStream s = File.OpenRead(file)) sum = BitConverter.ToString(sha.ComputeHash(s)).Replace("-", "").ToLowerInvariant();
            if (sum != DriverSum) throw new Exception("the driver's file isn't the one that was expected, so it wasn't used");
            int code = Tool(file, "-install -silent");
            if (code != 0 && code != 3010) throw new Exception("the PawnIO driver didn't install (code " + code + ")");
        } finally { try { File.Delete(file); } catch (Exception) { } }
    }

    static void Task() {
        string exe = Path.Combine(Program.Home, Path.GetFileName(Assembly.GetExecutingAssembly().Location));
        string file = Path.Combine(Program.Home, "task.xml");
        File.WriteAllText(file, TaskText(exe), Encoding.Unicode);
        try {
            if (Tool("schtasks.exe", "/Create /F /TN \"" + Program.Name + "\" /XML \"" + file + "\"") != 0) throw new Exception("Windows didn't accept the task that starts it");
        } finally { File.Delete(file); }
        if (Tool("schtasks.exe", "/Run /TN \"" + Program.Name + "\"") != 0) throw new Exception("Windows couldn't start it");
    }

    public static string TaskText(string exe) {
        return "<?xml version=\"1.0\" encoding=\"UTF-16\"?>\r\n<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\r\n" +
            "  <RegistrationInfo><Description>Reads the temperatures for PC Scanner. Turn it off in the PC Scanner Temps window.</Description></RegistrationInfo>\r\n" +
            "  <Triggers><BootTrigger><Enabled>true</Enabled></BootTrigger></Triggers>\r\n" +
            "  <Principals><Principal id=\"Author\"><UserId>S-1-5-18</UserId><RunLevel>HighestAvailable</RunLevel></Principal></Principals>\r\n" +
            "  <Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>" +
            "<AllowHardTerminate>true</AllowHardTerminate><StartWhenAvailable>true</StartWhenAvailable><ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>7</Priority><RestartOnFailure><Interval>PT1M</Interval><Count>3</Count></RestartOnFailure></Settings>\r\n" +
            "  <Actions Context=\"Author\"><Exec><Command>" + System.Security.SecurityElement.Escape(exe) + "</Command><Arguments>-serve</Arguments></Exec></Actions>\r\n</Task>\r\n";
    }
}
