// Starship: Co-op Unleashed installer (2-4 player campaign co-op for Star Fox 64, modded by RionRage).
// One exe: the game files ride along as an embedded zip. Installs per user (no admin), adds shortcuts and an
// Add/Remove Programs entry, and offers to add the game to Steam. The same exe, copied into the game folder as
// Uninstall.exe, removes it again.
//
// Switches (for testing / scripting):
//   /S                 silent install, no dialogs
//   /D=<folder>        install folder
//   /ROM=<file>        Star Fox 64 ROM to copy in for first-launch extraction
//   /NOSTEAM           don't add to Steam (silent mode never touches Steam unless /STEAM is given)
//   /NOSHORTCUTS       no desktop / Start Menu shortcuts and no Add/Remove Programs entry
//   /VDFTEST=<file>    self-test the shortcuts.vdf code on a COPY of a shortcuts.vdf, then exit
//   /uninstall         remove the game (used by Uninstall.exe)
//   /UPDATE /D=<folder> update an existing install (started by the game's update check): waits for the game to
//                      close, installs quietly with a progress window, then starts the game again

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("Starship: Co-op Unleashed Setup")]
[assembly: AssemblyDescription("Star Fox 64 - 2D / 3D / VR Combo, up to 4 players on one PC (built on Starship) - modded by RionRage")]
[assembly: AssemblyCompany("RionRage")]
[assembly: AssemblyProduct("Starship: Co-op Unleashed")]
[assembly: AssemblyVersion(BuildInfo.FileVersion)]
[assembly: AssemblyFileVersion(BuildInfo.FileVersion)]
[assembly: AssemblyInformationalVersion(Info.VersionLabel)]

static class Info {
    public const string AppName = "Starship: Co-op Unleashed";
    public const string ShortName = "Starship Co-op Unleashed";
    public const string Subtitle = "Star Fox 64 \u2014 2D / 3D / VR Combo: up to 4 players on one PC";
    public const string Tagline = "Up to four pilots. One epic campaign.";
    public const string Credit = "Split-screen co-op mod by RionRage";
    public const string Version = BuildInfo.Version;       // BuildInfo.cs is written by make-release.ps1
    public const string VersionLabel = BuildInfo.VersionLabel;
    public const string UninstallKey = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\StarshipCoopRionRage";
    public const string ExeName = "Starship.exe";
    // Files the player makes or owns: never overwritten by an update, kept by default on uninstall
    public static readonly string[] UserFiles = { "starship.cfg.json", "default.sav", "sf64.o2r", "baserom.z64", "imgui.ini",
                                                  @"mods\sf64jp.o2r", @"mods\sf64eu.o2r", @"mods\sf64cn.o2r" };
    // Every file that this or an earlier version installed, one per line: what the uninstaller may delete
    public const string FileList = "installed-files.txt";
}

static class Program {
    [STAThread]
    static int Main(string[] args) {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        var opt = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        foreach (var a in args) {
            string s = a.TrimStart('/', '-');
            int eq = s.IndexOf('=');
            if (eq > 0) opt[s.Substring(0, eq)] = s.Substring(eq + 1).Trim('"');
            else opt[s] = "";
        }
        try {
            if (opt.ContainsKey("VDFTEST")) return Steam.SelfTest(opt["VDFTEST"]);
            if (opt.ContainsKey("SNAPSHOT")) { // save a picture of the setup window (for checking its layout)
                using (var f = new SetupForm()) {
                    f.StartPosition = FormStartPosition.Manual; f.Location = new Point(-5000, -5000); f.ShowInTaskbar = false;
                    f.Show(); Application.DoEvents();
                    using (var bmp = new Bitmap(f.Width, f.Height)) { f.DrawToBitmap(bmp, new Rectangle(0, 0, f.Width, f.Height)); bmp.Save(opt["SNAPSHOT"]); }
                }
                return 0;
            }
            if (opt.ContainsKey("uninstall")) { Uninstaller.Run(opt.ContainsKey("S")); return 0; }
            if (opt.ContainsKey("UPDATE")) { Updater.Run(opt.ContainsKey("D") ? opt["D"] : Installer.DefaultFolder()); return 0; }
            if (opt.ContainsKey("S")) {
                string dir = opt.ContainsKey("D") ? opt["D"] : Installer.DefaultFolder();
                string rom = opt.ContainsKey("ROM") ? opt["ROM"] : null;
                Installer.Install(dir, rom, !opt.ContainsKey("NOSHORTCUTS"), !opt.ContainsKey("NOSHORTCUTS"), null);
                if (opt.ContainsKey("STEAM")) Steam.AddInteractive(Path.Combine(dir, Info.ExeName), dir, true);
                Console.WriteLine("Installed to " + dir);
                return 0;
            }
            Application.Run(new SetupForm());
            return 0;
        } catch (Exception e) {
            if (opt.ContainsKey("S") || opt.ContainsKey("VDFTEST")) { Console.Error.WriteLine(e); return 1; }
            MessageBox.Show(e.Message, Info.ShortName + " Setup", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Installing
// ---------------------------------------------------------------------------------------------------------------
static class Installer {
    public static string DefaultFolder() {
        return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Games", "Starship Co-op");
    }

    public static bool IsProtectedFolder(string dir) {
        string full = Path.GetFullPath(dir).TrimEnd('\\') + "\\";
        foreach (var sf in new[] { Environment.SpecialFolder.ProgramFiles, Environment.SpecialFolder.ProgramFilesX86,
                                   Environment.SpecialFolder.Windows }) {
            string p = Environment.GetFolderPath(sf);
            if (!string.IsNullOrEmpty(p) && full.StartsWith(p.TrimEnd('\\') + "\\", StringComparison.OrdinalIgnoreCase))
                return true;
        }
        return false;
    }

    public static bool GameRunningFrom(string dir) {
        string exe = Path.GetFullPath(Path.Combine(dir, Info.ExeName));
        foreach (var p in Process.GetProcessesByName("Starship")) {
            try { if (string.Equals(p.MainModule.FileName, exe, StringComparison.OrdinalIgnoreCase)) return true; }
            catch { }
        }
        return false;
    }

    // The game files this setup carries, as paths in the game folder
    public static List<string> PayloadFiles() {
        using (var res = Assembly.GetExecutingAssembly().GetManifestResourceStream("payload.zip"))
        using (var zip = new ZipArchive(res, ZipArchiveMode.Read))
            return zip.Entries.Select(e => e.FullName.Replace('/', '\\')).Where(f => !f.EndsWith("\\")).ToList();
    }

    // progress: 0..100
    public static void Install(string dir, string romPath, bool desktopShortcut, bool startMenu, Action<int, string> progress) {
        if (progress == null) progress = (a, b) => { };
        dir = Path.GetFullPath(dir);
        if (IsProtectedFolder(dir))
            throw new Exception("Please pick a folder you own (for example in your user folder).\n" +
                                "The game saves its settings next to itself, so it can't live in Program Files.");
        if (GameRunningFrom(dir)) throw new Exception("The game is running from that folder. Close it and try again.");
        if (!string.IsNullOrEmpty(romPath) && !File.Exists(romPath)) throw new Exception("ROM file not found:\n" + romPath);

        Directory.CreateDirectory(dir);
        progress(2, "Copying game files...");
        using (var res = Assembly.GetExecutingAssembly().GetManifestResourceStream("payload.zip"))
        using (var zip = new ZipArchive(res, ZipArchiveMode.Read)) {
            int n = 0, total = zip.Entries.Count;
            foreach (var e in zip.Entries) {
                n++;
                string target = Path.GetFullPath(Path.Combine(dir, e.FullName.Replace('/', '\\')));
                if (!target.StartsWith(dir, StringComparison.OrdinalIgnoreCase)) continue; // stay inside the folder
                if (e.FullName.EndsWith("/")) { Directory.CreateDirectory(target); continue; }
                Directory.CreateDirectory(Path.GetDirectoryName(target));
                bool userFile = Info.UserFiles.Contains(e.FullName, StringComparer.OrdinalIgnoreCase);
                if (userFile && File.Exists(target)) continue; // keep the player's settings on an update
                e.ExtractToFile(target, true);
                progress(2 + 80 * n / Math.Max(1, total), "Copying game files...");
            }
        }

        if (!string.IsNullOrEmpty(romPath)) {
            progress(84, "Copying your ROM...");
            if (romPath.EndsWith(".o2r", StringComparison.OrdinalIgnoreCase))
                File.Copy(romPath, Path.Combine(dir, "sf64.o2r"), true); // already-extracted game data
            else if (!File.Exists(Path.Combine(dir, "sf64.o2r")))
                File.Copy(romPath, Path.Combine(dir, "baserom.z64"), true); // extracted on first launch
        }

        // A copy of this setup, as the uninstaller
        progress(88, "Finishing...");
        string self = Assembly.GetExecutingAssembly().Location;
        string uninst = Path.Combine(dir, "Uninstall.exe");
        if (!string.Equals(Path.GetFullPath(self), uninst, StringComparison.OrdinalIgnoreCase)) File.Copy(self, uninst, true);
        // Add this version's files to the list, so files that only an earlier version had can still be removed
        string list = Path.Combine(dir, Info.FileList);
        File.WriteAllLines(list, (File.Exists(list) ? File.ReadAllLines(list) : new string[0])
                                     .Union(PayloadFiles(), StringComparer.OrdinalIgnoreCase).ToArray());

        string exe = Path.Combine(dir, Info.ExeName);
        if (desktopShortcut)
            Shortcuts.Create(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory),
                                          Info.ShortName + ".lnk"), exe, dir);
        if (startMenu) {
            string sm = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), Info.ShortName);
            Directory.CreateDirectory(sm);
            Shortcuts.Create(Path.Combine(sm, Info.ShortName + ".lnk"), exe, dir);
            Shortcuts.Create(Path.Combine(sm, "Uninstall " + Info.ShortName + ".lnk"), uninst, dir, "/uninstall");
        }
        if (desktopShortcut || startMenu) {
            using (var k = Registry.CurrentUser.CreateSubKey(Info.UninstallKey)) {
                k.SetValue("DisplayName", Info.AppName + " - modded by RionRage");
                k.SetValue("DisplayVersion", Info.Version);
                k.SetValue("Publisher", "RionRage");
                k.SetValue("DisplayIcon", exe);
                k.SetValue("InstallLocation", dir);
                k.SetValue("UninstallString", "\"" + uninst + "\" /uninstall");
                k.SetValue("NoModify", 1, RegistryValueKind.DWord);
                k.SetValue("NoRepair", 1, RegistryValueKind.DWord);
            }
        }
        progress(100, "Done.");
    }
}

static class Shortcuts {
    public static void Create(string lnk, string target, string workDir, string args = "") {
        Type t = Type.GetTypeFromProgID("WScript.Shell");
        object shell = Activator.CreateInstance(t);
        object sc = t.InvokeMember("CreateShortcut", BindingFlags.InvokeMethod, null, shell, new object[] { lnk });
        Type st = sc.GetType();
        st.InvokeMember("TargetPath", BindingFlags.SetProperty, null, sc, new object[] { target });
        st.InvokeMember("WorkingDirectory", BindingFlags.SetProperty, null, sc, new object[] { workDir });
        st.InvokeMember("Arguments", BindingFlags.SetProperty, null, sc, new object[] { args });
        st.InvokeMember("Description", BindingFlags.SetProperty, null, sc, new object[] { Info.AppName + " - " + Info.Credit });
        st.InvokeMember("IconLocation", BindingFlags.SetProperty, null, sc,
                        new object[] { Path.Combine(workDir, Info.ExeName) + ",0" });
        st.InvokeMember("Save", BindingFlags.InvokeMethod, null, sc, null);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Steam (non-Steam game shortcut in userdata\<account>\config\shortcuts.vdf, a binary KeyValues file)
// ---------------------------------------------------------------------------------------------------------------
class VNode {
    public byte Type;   // 0 map, 1 string, 2 int32, 3 float, 4 ptr, 6 color, 7 uint64, 10 int64
    public string Key;
    public byte[] Raw;  // value bytes (strings without their terminating 0)
    public List<VNode> Children;
    public VNode Child(string key) {
        return Children == null ? null : Children.FirstOrDefault(c => string.Equals(c.Key, key, StringComparison.OrdinalIgnoreCase));
    }
    public string Str { get { return Raw == null ? null : Encoding.UTF8.GetString(Raw); } }
}

static class Vdf {
    static byte[] ReadCStr(BinaryReader r) {
        var ms = new MemoryStream();
        byte b;
        while ((b = r.ReadByte()) != 0) ms.WriteByte(b);
        return ms.ToArray();
    }

    public static List<VNode> ReadMap(BinaryReader r) {
        var list = new List<VNode>();
        while (true) {
            byte t = r.ReadByte();
            if (t == 8) return list;
            var n = new VNode { Type = t, Key = Encoding.UTF8.GetString(ReadCStr(r)) };
            switch (t) {
                case 0: n.Children = ReadMap(r); break;
                case 1: n.Raw = ReadCStr(r); break;
                case 2: case 3: case 4: case 6: n.Raw = r.ReadBytes(4); break;
                case 7: case 10: n.Raw = r.ReadBytes(8); break;
                default: throw new Exception("Unknown entry type " + t + " in shortcuts.vdf; leaving it untouched.");
            }
            list.Add(n);
        }
    }

    public static void WriteMap(BinaryWriter w, List<VNode> list) {
        foreach (var n in list) {
            w.Write(n.Type);
            w.Write(Encoding.UTF8.GetBytes(n.Key)); w.Write((byte)0);
            if (n.Type == 0) WriteMap(w, n.Children);
            else { w.Write(n.Raw); if (n.Type == 1) w.Write((byte)0); }
        }
        w.Write((byte)8);
    }

    public static List<VNode> Load(string path) {
        using (var r = new BinaryReader(File.OpenRead(path))) return ReadMap(r);
    }

    public static byte[] Save(List<VNode> root) {
        var ms = new MemoryStream();
        using (var w = new BinaryWriter(ms)) WriteMap(w, root);
        return ms.ToArray();
    }

    public static VNode S(string k, string v) { return new VNode { Type = 1, Key = k, Raw = Encoding.UTF8.GetBytes(v) }; }
    public static VNode I(string k, uint v) { return new VNode { Type = 2, Key = k, Raw = BitConverter.GetBytes(v) }; }
}

static class Steam {
    public static string FindSteam() {
        using (var k = Registry.CurrentUser.OpenSubKey(@"Software\Valve\Steam")) {
            string p = k == null ? null : k.GetValue("SteamPath") as string;
            if (!string.IsNullOrEmpty(p) && Directory.Exists(p)) return p.Replace('/', '\\');
        }
        foreach (var p in new[] { @"C:\Program Files (x86)\Steam", @"C:\Program Files\Steam" })
            if (Directory.Exists(p)) return p;
        return null;
    }

    public static List<string> ShortcutFiles(string steam) {
        var files = new List<string>();
        string ud = Path.Combine(steam, "userdata");
        if (!Directory.Exists(ud)) return files;
        foreach (var d in Directory.GetDirectories(ud)) {
            string id = Path.GetFileName(d);
            if (id == "0" || !id.All(char.IsDigit)) continue;
            string cfg = Path.Combine(d, "config");
            if (Directory.Exists(cfg)) files.Add(Path.Combine(cfg, "shortcuts.vdf"));
        }
        return files;
    }

    static uint Crc32(byte[] data) {
        uint crc = 0xFFFFFFFF;
        foreach (byte b in data) {
            crc ^= b;
            for (int i = 0; i < 8; i++) crc = (crc & 1) != 0 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
        }
        return ~crc;
    }

    public static uint ShortcutAppId(string quotedExe, string name) {
        return Crc32(Encoding.UTF8.GetBytes(quotedExe + name)) | 0x80000000u;
    }

    static VNode Shortcuts(List<VNode> root, bool create) {
        VNode sc = root.FirstOrDefault(n => n.Type == 0 && string.Equals(n.Key, "shortcuts", StringComparison.OrdinalIgnoreCase));
        if (sc == null && create) { sc = new VNode { Type = 0, Key = "shortcuts", Children = new List<VNode>() }; root.Add(sc); }
        return sc;
    }

    static bool IsOurs(VNode e, string exe) {
        var ex = e.Child("Exe");
        return ex != null && ex.Str != null && ex.Str.Trim('"').Equals(exe, StringComparison.OrdinalIgnoreCase);
    }

    static void WriteSafely(string vdfPath, List<VNode> root) {
        byte[] data = Vdf.Save(root);
        // Make sure what we write reads back before touching the real file
        using (var r = new BinaryReader(new MemoryStream(data))) Vdf.ReadMap(r);
        if (File.Exists(vdfPath)) {
            string bak = vdfPath + ".bak-starship-coop";
            if (!File.Exists(bak)) File.Copy(vdfPath, bak);
        }
        string tmp = vdfPath + ".tmp";
        File.WriteAllBytes(tmp, data);
        if (File.Exists(vdfPath)) File.Replace(tmp, vdfPath, null); else File.Move(tmp, vdfPath);
    }

    // Returns: 1 added, 0 already there
    public static int AddToFile(string vdfPath, string exe, string dir) {
        List<VNode> root = File.Exists(vdfPath) ? Vdf.Load(vdfPath) : new List<VNode>();
        VNode sc = Shortcuts(root, true);
        if (sc.Children.Any(e => IsOurs(e, exe))) return 0;
        int idx = 0;
        foreach (var e in sc.Children) { int v; if (int.TryParse(e.Key, out v) && v >= idx) idx = v + 1; }
        string qExe = "\"" + exe + "\"";
        sc.Children.Add(new VNode { Type = 0, Key = idx.ToString(), Children = new List<VNode> {
            Vdf.I("appid", ShortcutAppId(qExe, Info.AppName)),
            Vdf.S("AppName", Info.AppName),
            Vdf.S("Exe", qExe),
            Vdf.S("StartDir", "\"" + dir + "\""),
            Vdf.S("icon", exe),
            Vdf.S("ShortcutPath", ""),
            Vdf.S("LaunchOptions", ""),
            Vdf.I("IsHidden", 0), Vdf.I("AllowDesktopConfig", 1), Vdf.I("AllowOverlay", 1), Vdf.I("OpenVR", 0),
            Vdf.I("Devkit", 0), Vdf.S("DevkitGameID", ""), Vdf.I("DevkitOverrideAppID", 0), Vdf.I("LastPlayTime", 0),
            Vdf.S("FlatpakAppID", ""),
            new VNode { Type = 0, Key = "tags", Children = new List<VNode>() },
        } });
        WriteSafely(vdfPath, root);
        return 1;
    }

    // Returns how many entries were removed
    public static int RemoveFromFile(string vdfPath, string exe) {
        if (!File.Exists(vdfPath)) return 0;
        List<VNode> root = Vdf.Load(vdfPath);
        VNode sc = Shortcuts(root, false);
        if (sc == null) return 0;
        int removed = sc.Children.RemoveAll(e => IsOurs(e, exe));
        if (removed == 0) return 0;
        // Renumber so the keys stay 0..n-1
        for (int i = 0; i < sc.Children.Count; i++) sc.Children[i].Key = i.ToString();
        WriteSafely(vdfPath, root);
        return removed;
    }

    public static bool InSteam(string exe) {
        string steam = FindSteam();
        if (steam == null) return false;
        foreach (var f in ShortcutFiles(steam)) {
            try {
                if (!File.Exists(f)) continue;
                var sc = Shortcuts(Vdf.Load(f), false);
                if (sc != null && sc.Children.Any(e => IsOurs(e, exe))) return true;
            } catch { }
        }
        return false;
    }

    static bool SteamRunning() { return Process.GetProcessesByName("steam").Length > 0; }

    // Steam rewrites shortcuts.vdf when it exits, so it has to be closed while we edit it.
    // Returns true if Steam is closed (or wasn't running); wasRunning tells the caller to offer a restart.
    static bool CloseSteam(string steam, bool silent, out bool wasRunning) {
        wasRunning = SteamRunning();
        if (!wasRunning) return true;
        if (!silent && MessageBox.Show("Steam has to close for a moment so the game can be added to your library.\n\n" +
                                       "Close Steam now? (It will be offered to start again afterwards.)",
                                       Info.ShortName + " Setup", MessageBoxButtons.OKCancel, MessageBoxIcon.Information) != DialogResult.OK)
            return false;
        try { Process.Start(Path.Combine(steam, "steam.exe"), "-shutdown"); } catch { }
        for (int i = 0; i < 60 && SteamRunning(); i++) Thread.Sleep(500);
        Thread.Sleep(1500); // let it finish writing its files
        return !SteamRunning();
    }

    public static void AddInteractive(string exe, string dir, bool silent) {
        string steam = FindSteam();
        if (steam == null) {
            if (!silent) MessageBox.Show("Steam doesn't seem to be installed on this computer, so the game wasn't added to it.",
                                         Info.ShortName + " Setup", MessageBoxButtons.OK, MessageBoxIcon.Information);
            return;
        }
        var files = ShortcutFiles(steam);
        if (files.Count == 0) {
            if (!silent) MessageBox.Show("No Steam account has signed in on this computer yet. Sign in to Steam once, then run Setup again " +
                                         "to add the game.", Info.ShortName + " Setup", MessageBoxButtons.OK, MessageBoxIcon.Information);
            return;
        }
        bool wasRunning;
        if (!CloseSteam(steam, silent, out wasRunning)) {
            if (!silent) MessageBox.Show("The game wasn't added to Steam. Run Setup again whenever you like to add it.",
                                         Info.ShortName + " Setup", MessageBoxButtons.OK, MessageBoxIcon.Information);
            return;
        }
        int added = 0, already = 0;
        var errors = new List<string>();
        foreach (var f in files) {
            try { if (AddToFile(f, exe, dir) == 1) added++; else already++; }
            catch (Exception e) { errors.Add(e.Message); }
        }
        if (!silent) {
            string msg = added > 0 ? "\"" + Info.AppName + "\" is now in your Steam library (under Non-Steam games)."
                       : already > 0 ? "It was already in your Steam library."
                       : "The game couldn't be added to Steam:\n" + string.Join("\n", errors);
            if (wasRunning) {
                if (MessageBox.Show(msg + "\n\nStart Steam again now?", Info.ShortName + " Setup", MessageBoxButtons.YesNo,
                                    MessageBoxIcon.Information) == DialogResult.Yes)
                    try { Process.Start(Path.Combine(steam, "steam.exe")); } catch { }
            } else {
                MessageBox.Show(msg, Info.ShortName + " Setup", MessageBoxButtons.OK, MessageBoxIcon.Information);
            }
        }
    }

    public static void RemoveInteractive(string exe, bool silent) {
        string steam = FindSteam();
        if (steam == null) return;
        bool wasRunning;
        if (!CloseSteam(steam, silent, out wasRunning)) return;
        foreach (var f in ShortcutFiles(steam)) { try { RemoveFromFile(f, exe); } catch { } }
        if (wasRunning && !silent) try { Process.Start(Path.Combine(steam, "steam.exe")); } catch { }
    }

    // Exercise the vdf code on a copy: unchanged round trip, add, add again (no duplicate), remove.
    public static int SelfTest(string copy) {
        byte[] orig = File.ReadAllBytes(copy);
        byte[] round = Vdf.Save(Vdf.Load(copy));
        Console.WriteLine("round trip identical: " + orig.SequenceEqual(round));
        string exe = @"C:\Test Folder\Starship Co-op\Starship.exe";
        int before = Shortcuts(Vdf.Load(copy), true).Children.Count;
        Console.WriteLine("add: " + AddToFile(copy, exe, Path.GetDirectoryName(exe)));
        Console.WriteLine("add again: " + AddToFile(copy, exe, Path.GetDirectoryName(exe)));
        var sc = Shortcuts(Vdf.Load(copy), true);
        Console.WriteLine("entries before/after: " + before + "/" + sc.Children.Count);
        var last = sc.Children.Last();
        Console.WriteLine("new entry: key=" + last.Key + " name=" + last.Child("AppName").Str + " exe=" + last.Child("Exe").Str +
                          " appid=" + BitConverter.ToUInt32(last.Child("appid").Raw, 0));
        Console.WriteLine("remove: " + RemoveFromFile(copy, exe));
        Console.WriteLine("back to original: " + orig.SequenceEqual(File.ReadAllBytes(copy)));
        return 0;
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Uninstalling
// ---------------------------------------------------------------------------------------------------------------
static class Uninstaller {
    public static void Run(bool silent) {
        string dir = Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location);
        string exe = Path.Combine(dir, Info.ExeName);
        if (!File.Exists(exe)) {
            if (!silent) MessageBox.Show("Starship: Co-op Unleashed doesn't seem to be installed in\n" + dir, Info.ShortName,
                                         MessageBoxButtons.OK, MessageBoxIcon.Information);
            return;
        }
        if (!silent && MessageBox.Show("Remove " + Info.AppName + " from\n" + dir + " ?", "Uninstall " + Info.ShortName,
                                       MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
            return;
        if (Installer.GameRunningFrom(dir)) {
            if (!silent) MessageBox.Show("Close the game first, then uninstall again.", Info.ShortName, MessageBoxButtons.OK,
                                         MessageBoxIcon.Warning);
            return;
        }
        bool keep = silent || MessageBox.Show("Keep your saves, settings, ROM copy and extracted game data, so a later reinstall " +
                                              "picks up where you left off?", "Uninstall " + Info.ShortName, MessageBoxButtons.YesNo,
                                              MessageBoxIcon.Question) == DialogResult.Yes;
        if (Steam.InSteam(exe) && (silent || MessageBox.Show("Also remove the game from your Steam library?", "Uninstall " + Info.ShortName,
                                                               MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes))
            Steam.RemoveInteractive(exe, silent);

        // Shortcuts and the Add/Remove Programs entry
        TryDelete(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), Info.ShortName + ".lnk"));
        string sm = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), Info.ShortName);
        try { if (Directory.Exists(sm)) Directory.Delete(sm, true); } catch { }
        try { Registry.CurrentUser.DeleteSubKeyTree(Info.UninstallKey, false); } catch { }

        // Game files (this exe is removed by a short script once it has exited). Only what the installer or the game put
        // here: the folder can hold the player's own files too, such as mods, or everything that was already in it
        string self = Assembly.GetExecutingAssembly().Location;
        string list = Path.Combine(dir, Info.FileList);
        var files = Installer.PayloadFiles();
        if (File.Exists(list)) files.AddRange(File.ReadAllLines(list));
        files.AddRange(new[] { Info.FileList, "torch.hash.yml" }); // the second is left over from extracting the ROM
        string logs = Path.Combine(dir, "logs");
        if (Directory.Exists(logs)) files.AddRange(Directory.GetFiles(logs, "Starship*.log"));
        files.RemoveAll(f => Info.UserFiles.Contains(f, StringComparer.OrdinalIgnoreCase));
        if (!keep) files.AddRange(Info.UserFiles);

        string root = dir.TrimEnd('\\') + "\\";
        var folders = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var f in files) {
            string full;
            try { full = Path.GetFullPath(Path.Combine(dir, f)); } catch { continue; } // a damaged line in the list
            if (!full.StartsWith(root, StringComparison.OrdinalIgnoreCase)) continue;  // stay inside the folder
            TryDelete(full);
            for (string d = Path.GetDirectoryName(full); d.Length > root.Length; d = Path.GetDirectoryName(d)) folders.Add(d);
        }
        foreach (var d in folders.OrderByDescending(x => x.Length))
            try { if (!Directory.EnumerateFileSystemEntries(d).Any()) Directory.Delete(d); } catch { }

        string cmd = "/c ping 127.0.0.1 -n 3 >nul & del /f /q \"" + self + "\" & rmdir \"" + dir + "\" 2>nul";
        Process.Start(new ProcessStartInfo("cmd.exe", cmd) { CreateNoWindow = true, UseShellExecute = false, WorkingDirectory = Path.GetTempPath() });
        string left = keep ? "Your saves, settings and mods were kept in"
                    : Directory.GetFileSystemEntries(dir).Length > 1 ? "Files that aren't part of the game were left in" : null;
        if (!silent) MessageBox.Show(Info.AppName + " was removed." + (left == null ? "" : "\n\n" + left + "\n" + dir),
                                     "Uninstall " + Info.ShortName, MessageBoxButtons.OK, MessageBoxIcon.Information);
    }

    static void TryDelete(string f) { try { if (File.Exists(f)) File.Delete(f); } catch { } }
}

// ---------------------------------------------------------------------------------------------------------------
// The setup window
// ---------------------------------------------------------------------------------------------------------------
class SetupForm : Form {
    TextBox folder = new TextBox(), rom = new TextBox();
    CheckBox desktop = new CheckBox(), startMenu = new CheckBox(), launch = new CheckBox();
    Button install = new Button(), cancel = new Button();
    ProgressBar bar = new ProgressBar();
    Label status = new Label();

    public SetupForm() {
        Text = Info.ShortName + " Setup";
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        AutoScaleMode = AutoScaleMode.Dpi;
        ClientSize = new Size(560, 430);
        Font = new Font("Segoe UI", 9f);
        try { Icon = Icon.ExtractAssociatedIcon(Assembly.GetExecutingAssembly().Location); } catch { }

        var banner = new Panel { Dock = DockStyle.Top, Height = 78, BackColor = Color.FromArgb(18, 24, 48) };
        banner.Controls.Add(new Label { Text = "Starship: Co-op Unleashed", ForeColor = Color.White, Font = new Font("Segoe UI", 18f, FontStyle.Bold),
                                        AutoSize = true, Location = new Point(18, 10), BackColor = Color.Transparent });
        banner.Controls.Add(new Label { Text = Info.Subtitle + "   \u2022   " + Info.VersionLabel + "   \u2022   modded by RionRage", ForeColor = Color.FromArgb(150, 200, 255),
                                        AutoSize = true, Location = new Point(21, 48), BackColor = Color.Transparent });
        Controls.Add(banner);

        int y = 92;
        Controls.Add(new Label { Text = Info.Tagline + " Plug in the controllers and pick the layout in the Co-op menu (F1). " +
                                        "Built on Starship by HarbourMasters.",
                                 Location = new Point(18, y), Size = new Size(524, 36) });
        y += 44;
        Controls.Add(new Label { Text = "Install to:", Location = new Point(18, y), AutoSize = true });
        y += 20;
        folder.Location = new Point(18, y); folder.Width = 432; folder.Text = Installer.DefaultFolder();
        Controls.Add(folder);
        var browse = new Button { Text = "Browse...", Location = new Point(458, y - 1), Width = 84 };
        browse.Click += (s, e) => {
            using (var d = new FolderBrowserDialog { Description = "Choose where to install " + Info.ShortName, SelectedPath = folder.Text }) {
                if (d.ShowDialog(this) == DialogResult.OK) folder.Text = d.SelectedPath;
            }
        };
        Controls.Add(browse);

        y += 38;
        Controls.Add(new Label { Text = "Your Star Fox 64 ROM (.z64) - optional. Pick it now and the game sets itself up on first launch; " +
                                        "otherwise it asks for it then. Not needed when updating.",
                                 Location = new Point(18, y), Size = new Size(524, 34) });
        y += 36;
        rom.Location = new Point(18, y); rom.Width = 432;
        Controls.Add(rom);
        var browseRom = new Button { Text = "Browse...", Location = new Point(458, y - 1), Width = 84 };
        browseRom.Click += (s, e) => {
            using (var d = new OpenFileDialog { Title = "Select your Star Fox 64 ROM",
                                                Filter = "Star Fox 64 ROM or extracted data (*.z64;sf64.o2r)|*.z64;sf64.o2r|All files (*.*)|*.*" }) {
                if (d.ShowDialog(this) == DialogResult.OK) rom.Text = d.FileName;
            }
        };
        Controls.Add(browseRom);

        y += 40;
        desktop.Text = "Desktop shortcut"; desktop.Checked = true; desktop.Location = new Point(18, y); desktop.AutoSize = true;
        startMenu.Text = "Start Menu shortcut"; startMenu.Checked = true; startMenu.Location = new Point(170, y); startMenu.AutoSize = true;
        launch.Text = "Play when done"; launch.Checked = false; launch.Location = new Point(340, y); launch.AutoSize = true;
        Controls.AddRange(new Control[] { desktop, startMenu, launch });

        y += 36;
        bar.Location = new Point(18, y); bar.Width = 524; bar.Height = 16;
        Controls.Add(bar);
        y += 22;
        status.Location = new Point(18, y); status.Size = new Size(524, 20); status.ForeColor = Color.DimGray;
        status.Text = "You'll be asked whether to add the game to Steam after it's installed.";
        Controls.Add(status);

        install.Text = "Install"; install.Width = 100; install.Location = new Point(334, 386);
        cancel.Text = "Cancel"; cancel.Width = 100; cancel.Location = new Point(442, 386);
        install.Click += (s, e) => DoInstall();
        cancel.Click += (s, e) => Close();
        Controls.Add(install); Controls.Add(cancel);
        AcceptButton = install; CancelButton = cancel;
    }

    void DoInstall() {
        string dir = folder.Text.Trim();
        if (dir.Length == 0) return;
        install.Enabled = cancel.Enabled = false;
        UseWaitCursor = true;
        try {
            Installer.Install(dir, rom.Text.Trim().Length > 0 ? rom.Text.Trim() : null, desktop.Checked, startMenu.Checked, (p, msg) => {
                bar.Value = Math.Max(0, Math.Min(100, p)); status.Text = msg; Application.DoEvents();
            });
        } catch (Exception e) {
            UseWaitCursor = false;
            install.Enabled = cancel.Enabled = true;
            status.Text = "";
            MessageBox.Show(this, e.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Error);
            return;
        }
        UseWaitCursor = false;
        dir = Path.GetFullPath(dir);
        string exe = Path.Combine(dir, Info.ExeName);

        if (Steam.InSteam(exe)) {
            status.Text = "Installed. It's already in your Steam library.";
        } else if (MessageBox.Show(this, "Installed!\n\nAdd \"" + Info.AppName + "\" to your Steam library?\n\n" +
                                         "It shows up under Non-Steam games, so you can launch it from Steam or Big Picture with " +
                                         "Steam Input for your controllers.", Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes) {
            Steam.AddInteractive(exe, dir, false);
        }
        if (launch.Checked) {
            try { Process.Start(new ProcessStartInfo(exe) { WorkingDirectory = dir }); } catch { }
        } else {
            MessageBox.Show(this, "All done. Have fun!\n\nThe co-op settings are in the Co-op menu (press F1 in game).", Text,
                            MessageBoxButtons.OK, MessageBoxIcon.Information);
        }
        Close();
    }
}


// ---------------------------------------------------------------------------------------------------------------
// Updating (started by the game when the player says yes to "A new version is available")
// ---------------------------------------------------------------------------------------------------------------
static class Updater {
    public static void Run(string dir) {
        dir = Path.GetFullPath(dir);
        var form = new Form { Text = Info.ShortName + " Update", Width = 440, Height = 150, FormBorderStyle = FormBorderStyle.FixedDialog,
                              MaximizeBox = false, MinimizeBox = false, StartPosition = FormStartPosition.CenterScreen, TopMost = true };
        var label = new Label { Text = "Waiting for the game to close...", Location = new Point(16, 16), Width = 400 };
        var bar = new ProgressBar { Location = new Point(16, 46), Width = 392, Height = 22 };
        form.Controls.Add(label); form.Controls.Add(bar);
        form.Show(); Application.DoEvents();
        try {
            for (int i = 0; i < 300 && Installer.GameRunningFrom(dir); i++) { Thread.Sleep(100); Application.DoEvents(); }
            string desktopLnk = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), Info.ShortName + ".lnk");
            string smDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), Info.ShortName);
            Installer.Install(dir, null, File.Exists(desktopLnk), Directory.Exists(smDir), (p, msg) => { // keep only the shortcuts it had
                bar.Value = Math.Max(0, Math.Min(100, p)); label.Text = msg; Application.DoEvents();
            });
            label.Text = "Updated to version " + Info.Version + ". Starting the game..."; bar.Value = 100; Application.DoEvents();
            Thread.Sleep(800);
            Process.Start(new ProcessStartInfo(Path.Combine(dir, Info.ExeName)) { WorkingDirectory = dir, UseShellExecute = true });
        } catch (Exception e) {
            form.Hide();
            MessageBox.Show("The update couldn't be installed:\n\n" + e.Message, Info.ShortName + " Update", MessageBoxButtons.OK, MessageBoxIcon.Error);
        }
        form.Close();
    }
}
