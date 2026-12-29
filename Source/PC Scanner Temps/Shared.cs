using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Security.AccessControl;
using System.Security.Principal;
using System.Text;

// What was read, as text that any program on this PC may read:
//   PCST1 <number>
//   <seconds since 1970>|<CPU>|<graphics card>|<how the CPU's was read>
//   <part>|<sensor>|<temperature>
//   END <the same number>
class Reading {
    public long When;
    public double Cpu = -1, Gpu = -1;
    public string How = "";
    public List<Row> Rows = new List<Row>();

    static string Clean(string s) { return (s ?? "").Replace('|', ' ').Replace('\n', ' ').Replace('\r', ' ').Replace('\0', ' ').Trim(); }
    static string Num(double v) { return v.ToString("0.0", CultureInfo.InvariantCulture); }

    public string ToText(int number) {
        StringBuilder b = new StringBuilder();
        b.Append("PCST1 ").Append(number).Append('\n');
        b.Append(When).Append('|').Append(Num(Cpu)).Append('|').Append(Num(Gpu)).Append('|').Append(Clean(How)).Append('\n');
        foreach (Row r in Rows) {
            if (b.Length > 24000) break;
            b.Append(Clean(r.Part)).Append('|').Append(Clean(r.Name)).Append('|').Append(Num(r.Value)).Append('\n');
        }
        return b.Append("END ").Append(number).Append('\n').ToString();
    }

    // Nothing if it was caught in the middle of being written
    public static Reading FromText(string text) {
        string[] lines = text.Split('\n');
        if (!lines[0].StartsWith("PCST1 ")) return null;
        int end = Array.IndexOf(lines, "END " + lines[0].Substring(6));
        if (end < 2) return null;
        string[] top = lines[1].Split('|');
        Reading r = new Reading();
        if (top.Length != 4 || !long.TryParse(top[0], out r.When) || !Read(top[1], out r.Cpu) || !Read(top[2], out r.Gpu)) return null;
        r.How = top[3];
        for (int i = 2; i < end; i++) {
            string[] f = lines[i].Split('|');
            double v;
            if (f.Length == 3 && Read(f[2], out v)) r.Rows.Add(new Row(f[0], f[1], v));
        }
        return r;
    }

    static bool Read(string s, out double v) { return double.TryParse(s, NumberStyles.Float, CultureInfo.InvariantCulture, out v); }
}

static class Shared {
    public const string MapName = @"Global\PCScannerTemps";
    public const int Size = 32768;
    public static string TestFile;
    static readonly DateTime Start = new DateTime(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc);

    public static long Now { get { return (long)(DateTime.UtcNow - Start).TotalSeconds; } }

    public static MemoryMappedFile Create() {
        MemoryMappedFileSecurity who = new MemoryMappedFileSecurity();
        who.AddAccessRule(new AccessRule<MemoryMappedFileRights>(new SecurityIdentifier(WellKnownSidType.WorldSid, null), MemoryMappedFileRights.Read, AccessControlType.Allow));
        who.AddAccessRule(new AccessRule<MemoryMappedFileRights>(new SecurityIdentifier(WellKnownSidType.LocalSystemSid, null), MemoryMappedFileRights.FullControl, AccessControlType.Allow));
        who.AddAccessRule(new AccessRule<MemoryMappedFileRights>(new SecurityIdentifier(WellKnownSidType.BuiltinAdministratorsSid, null), MemoryMappedFileRights.FullControl, AccessControlType.Allow));
        return MemoryMappedFile.CreateNew(MapName, Size, MemoryMappedFileAccess.ReadWrite, MemoryMappedFileOptions.None, who, HandleInheritability.None);
    }

    public static void Write(MemoryMappedFile map, Reading r, int number) {
        byte[] b = new byte[Size];
        byte[] text = Encoding.UTF8.GetBytes(r.ToText(number));
        Array.Copy(text, b, Math.Min(text.Length, Size - 1));
        using (MemoryMappedViewAccessor v = map.CreateViewAccessor(0, Size, MemoryMappedFileAccess.Write)) v.WriteArray(0, b, 0, Size);
    }

    // The newest reading, or nothing if there's none from the last 15 seconds
    public static Reading Read() {
        try {
            byte[] b = new byte[Size];
            if (TestFile != null) {
                byte[] f = File.ReadAllBytes(TestFile);
                Array.Copy(f, b, Math.Min(f.Length, Size - 1));
            } else {
                using (MemoryMappedFile map = MemoryMappedFile.OpenExisting(MapName, MemoryMappedFileRights.Read))
                using (MemoryMappedViewAccessor v = map.CreateViewAccessor(0, Size, MemoryMappedFileAccess.Read)) v.ReadArray(0, b, 0, Size);
            }
            int n = Array.IndexOf(b, (byte)0);
            Reading r = Reading.FromText(Encoding.UTF8.GetString(b, 0, n < 0 ? Size : n));
            return r != null && (TestFile != null || Math.Abs(Now - r.When) < 15) ? r : null;
        } catch (Exception) { return null; }
    }
}
