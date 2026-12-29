// PC Scanner Temps: reads this PC's real temperatures and shares them with PC Scanner.
//
//   (nothing)  the window
//   -setup     copies itself to Program Files, gets the PawnIO driver and starts reading (needs admin)
//   -remove    takes that away again (needs admin)
//   -serve     reads the sensors once every two seconds. Windows starts this one by itself after the setup.
//
// The part that needs admin rights only runs from Program Files, where no ordinary program can change it.
// What it reads is shared read-only, and never leaves this PC.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Net;
using System.Reflection;
using System.Security.AccessControl;
using System.Security.Cryptography;
using System.Security.Principal;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("PC Scanner Temps")]
[assembly: AssemblyProduct("PC Scanner")]
// This number only goes up when the part in Program Files has to be replaced, because that asks for permission
[assembly: AssemblyVersion("1.0.0.0")]
[assembly: AssemblyFileVersion("1.0.0.0")]

static class Program {
    public const string Name = "PC Scanner Temps";
    public static readonly string Home = Path.Combine(Environment.GetEnvironmentVariable("ProgramW6432") ?? Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), Name);
    public static string Here { get { return Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location); } }

    [STAThread]
    static int Main(string[] args) {
        // Two of the library's files ask for slightly different versions of the same one
        AppDomain.CurrentDomain.AssemblyResolve += delegate(object s, ResolveEventArgs e) {
            string file = Path.Combine(Here, new AssemblyName(e.Name).Name + ".dll");
            return File.Exists(file) ? Assembly.LoadFrom(file) : null;
        };
        string what = args.Length > 0 ? args[0] : "";
        if (what == "-serve") return Server.Run();
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        if (what == "-setup" || what == "-remove") {
            SetupWindow w = new SetupWindow(what == "-remove");
            Application.Run(w);
            return w.Worked ? 0 : 1;
        }
        if (args.Length > 1 && what == "-file") Shared.TestFile = args[1]; // for looking at the window without any sensors
        Application.Run(new MainWindow());
        return 0;
    }
}

// Lets the window (and the tests) work without the sensor library
class Row {
    public string Part, Name;
    public double Value;
    public Row(string part, string name, double value) { Part = part; Name = name; Value = value; }
}
