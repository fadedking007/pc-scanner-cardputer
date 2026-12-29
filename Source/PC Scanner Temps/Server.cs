using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Management;
using System.Runtime.CompilerServices;
using System.Threading;
using LibreHardwareMonitor.Hardware;

static class Server {
    static string logFile;
    static int logged;

    static void Log(string text) {
        if (logged++ > 60) return;
        try { File.AppendAllText(logFile, DateTime.Now.ToString("HH:mm:ss ") + text + Environment.NewLine); } catch (Exception) { }
    }

    public static int Run() {
        logFile = Path.Combine(Program.Here, "log.txt");
        try { File.WriteAllText(logFile, Program.Name + " " + DateTime.Now + Environment.NewLine); } catch (Exception) { }
        MemoryMappedFile map;
        try { map = Shared.Create(); } catch (Exception e) { Log("already running, or not allowed: " + e.Message); return 1; }
        try { Process.GetCurrentProcess().PriorityClass = ProcessPriorityClass.BelowNormal; } catch (Exception) { }
        Pick pick = new Pick();
        Sensors sensors = null;
        try { sensors = new Sensors(Log); } catch (Exception e) { Log("the sensor library didn't start: " + e); }
        string was = null;
        using (map)
            for (int n = 1; ; n = n % 1000000 + 1) {
                Stopwatch w = Stopwatch.StartNew();
                List<Row> cpu = new List<Row>(), gpu = new List<Row>(), board = new List<Row>(), acpi = new List<Row>(), zones = new List<Row>();
                double load = -1;
                if (sensors != null)
                    try { sensors.Read(cpu, gpu, board, out load); } catch (Exception e) { Log("reading: " + e.Message); }
                Reading r = new Reading();
                if (!HasCpu(cpu)) { Acpi(acpi); Zones(zones); }
                r.Cpu = pick.Cpu(cpu, board, acpi, zones, load, out r.How);
                r.Gpu = Pick.Gpu(gpu);
                r.When = Shared.Now;
                foreach (List<Row> l in new[] { cpu, gpu, board, acpi, zones }) r.Rows.AddRange(l);
                try { Shared.Write(map, r, n); } catch (Exception e) { Log("sharing: " + e.Message); }
                if (r.How != was) {
                    was = r.How;
                    Log("CPU " + r.Cpu + " from " + (was == "" ? "nothing" : was) + ", graphics " + r.Gpu + ", load " + load.ToString("0") + ", took " + w.ElapsedMilliseconds + " ms");
                    foreach (Row x in r.Rows) Log("  " + x.Part + ": " + x.Name + " " + x.Value.ToString("0.0"));
                }
                Thread.Sleep((int)Math.Max(500, 2000 - w.ElapsedMilliseconds));
            }
    }

    static bool HasCpu(List<Row> cpu) { foreach (Row r in cpu) if (r.Value > 5) return true; return false; }

    static void Acpi(List<Row> to) {
        try {
            using (ManagementObjectSearcher s = new ManagementObjectSearcher(@"root\WMI", "SELECT InstanceName, CurrentTemperature FROM MSAcpi_ThermalZoneTemperature"))
                foreach (ManagementBaseObject o in s.Get()) using (o) Add(to, "Firmware", Short(o["InstanceName"]), Convert.ToDouble(o["CurrentTemperature"]) / 10 - 273.15);
        } catch (Exception) { }
    }

    static void Zones(List<Row> to) {
        try {
            using (ManagementObjectSearcher s = new ManagementObjectSearcher(@"root\cimv2", "SELECT Name, Temperature, HighPrecisionTemperature FROM Win32_PerfFormattedData_Counters_ThermalZoneInformation"))
                foreach (ManagementBaseObject o in s.Get())
                    using (o) {
                        double fine = Convert.ToDouble(o["HighPrecisionTemperature"] ?? 0);
                        Add(to, "Windows", Short(o["Name"]), (fine > 0 ? fine / 10 : Convert.ToDouble(o["Temperature"] ?? 0)) - 273.15);
                    }
        } catch (Exception) { }
    }

    static string Short(object name) { string s = Convert.ToString(name); int at = s.LastIndexOfAny(new[] { '\\', '.' }); return at >= 0 ? s.Substring(at + 1) : s; }
    static void Add(List<Row> to, string part, string name, double v) { if (v > -40 && v < 150) to.Add(new Row(part, name, v)); }
}

// Everything that touches LibreHardwareMonitorLib
class Sensors {
    readonly Computer pc;

    [MethodImpl(MethodImplOptions.NoInlining)]
    public Sensors(Action<string> log) {
        pc = new Computer { IsCpuEnabled = true, IsGpuEnabled = true, IsMotherboardEnabled = true };
        pc.Open();
        log("PawnIO " + (LibreHardwareMonitor.PawnIo.PawnIo.IsInstalled ? "" + LibreHardwareMonitor.PawnIo.PawnIo.Version : "isn't installed"));
        foreach (IHardware h in pc.Hardware) log(h.HardwareType + ": " + h.Name);
    }

    public void Read(List<Row> cpu, List<Row> gpu, List<Row> board, out double load) {
        load = -1;
        foreach (IHardware h in pc.Hardware) {
            h.Update();
            string kind = h.HardwareType.ToString();
            List<Row> to = kind == "Cpu" ? cpu : kind.StartsWith("Gpu") ? gpu : board;
            Take(h, h.Name, to);
            if (kind == "Cpu")
                foreach (ISensor s in h.Sensors) if (s.SensorType == SensorType.Load && s.Name == "CPU Total" && s.Value.HasValue) load = s.Value.Value;
            foreach (IHardware sub in h.SubHardware) { sub.Update(); Take(sub, h.Name, to); }
        }
    }

    static void Take(IHardware h, string part, List<Row> to) {
        foreach (ISensor s in h.Sensors)
            if (s.SensorType == SensorType.Temperature && s.Value.HasValue && s.Value.Value > 0 && s.Value.Value < 150 && s.Name.IndexOf("Distance", StringComparison.Ordinal) < 0)
                to.Add(new Row(part, s.Name, s.Value.Value));
    }
}
