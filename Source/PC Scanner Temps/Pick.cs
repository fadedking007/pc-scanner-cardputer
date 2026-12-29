using System;
using System.Collections.Generic;
using System.Text.RegularExpressions;

// Decides which of all those numbers is the CPU's
class Pick {
    class Seen { public double Low, High; public int Odd; }
    readonly Dictionary<string, Seen> seen = new Dictionary<string, Seen>();

    static readonly string[] CpuNames = { "^CPU Package$", @"Tctl/Tdie", "Tctl", @"^Core \(Tdie\)", "Core Max", "Tdie", "Core #", "Core" };
    static readonly string[] BoardNames = { "^CPU Package$", @"^CPU \(PECI\)", "^CPU$", "^CPU Core$", "^CPU Diode", "^CPU Temperature", "^CPUTIN$", "^CPU Socket$" };
    static readonly string[] GpuNames = { "^GPU Core$", "^GPU Package$", "^GPU" };

    public static double Best(IList<Row> rows, string[] names) {
        foreach (string name in names) {
            double best = -1;
            foreach (Row r in rows) if (Good(r.Value) && Regex.IsMatch(r.Name, name) && !Regex.IsMatch(r.Name, "Distance|VRM|Average", RegexOptions.IgnoreCase) && r.Value > best) best = r.Value;
            if (best > 0) return best;
        }
        return -1;
    }

    static bool Good(double v) { return v > 5 && v < 125; }

    // Sensors that never move, or stay cold while the CPU works hard, aren't on the CPU
    public bool Real(string key, double v, double load) {
        Seen s;
        if (!seen.TryGetValue(key, out s)) seen[key] = s = new Seen { Low = v, High = v };
        if (v < s.Low) s.Low = v;
        if (v > s.High) s.High = v;
        if (v >= 40) s.Odd = 0; else if (load >= 50 && s.Odd < 5) s.Odd++;
        return s.High - s.Low >= 1 && s.Odd < 5;
    }

    // In order: the CPU itself, the chip on the motherboard, and then what Windows was told by the PC's maker
    public double Cpu(IList<Row> cpu, IList<Row> board, IList<Row> acpi, IList<Row> zones, double load, out string how) {
        double v = Best(cpu, CpuNames);
        if (v > 0) { how = "the CPU's own sensor"; return v; }
        v = Best(board, BoardNames);
        if (v > 0 && Real("board", v, load)) { how = "the motherboard's sensor"; return v; }
        v = Hottest("acpi ", acpi, load);
        if (v > 0) { how = "the PC's firmware (ACPI)"; return v; }
        v = Hottest("zone ", zones, load);
        if (v > 0) { how = "Windows (approximate)"; return v; }
        how = "";
        return -1;
    }

    double Hottest(string kind, IList<Row> rows, double load) {
        double best = -1;
        foreach (Row r in rows) if (Good(r.Value) && r.Value > 15 && Real(kind + r.Name, r.Value, load) && r.Value > best) best = r.Value;
        return best;
    }

    public static double Gpu(IList<Row> rows) { return Best(rows, GpuNames); }
}
