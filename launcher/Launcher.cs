// AladdinCore: richtet eine Kopie des eigenen Spiels ein, spielt unsere Modernisierung ein und
// startet sie. Es wird nichts vom Spiel mitgeliefert. (C# 5, csc.exe aus Windows)
//
// Eigenes Titelbild: liegt neben dem Launcher eine "art.png" (oder art.jpg), wird sie im
// Launcher und beim Laden gezeigt. Ohne Datei erscheint eine selbst gezeichnete Kulisse.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Interop;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Media.Imaging;
using System.Windows.Shapes;
using System.Windows.Threading;
using Microsoft.Win32;

[assembly: AssemblyTitle("AladdinCore")]
[assembly: AssemblyProduct("AladdinCore")]
[assembly: AssemblyVersion(App.Version + ".0.0")]
[assembly: AssemblyFileVersion(App.Version + ".0.0")]

static class Native
{
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
    [DllImport("user32.dll")] public static extern bool SystemParametersInfo(int action, int p, ref RECT r, int flags);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int ht, uint flags);
    [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int i);
    [DllImport("user32.dll")] public static extern int SetWindowLong(IntPtr h, int i, int v);
    [DllImport("user32.dll")] public static extern bool AdjustWindowRectEx(ref RECT r, int style, bool menu, int ex);
    [DllImport("user32.dll")] public static extern bool AllowSetForegroundWindow(int pid);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int left, top, right, bottom; }
}

static class Game
{
    const string RegPath = @"Software\AladdinRemaster\Registry\Software\Disney Interactive\Aladdin\1.0";
    const string OwnPath = @"Software\AladdinRemaster\Launcher";

    public static readonly string Home = AppDomain.CurrentDomain.BaseDirectory;
    public static readonly string Dir = System.IO.Path.Combine(Home, "Spiel") + "\\";

    public static string Folder { get { return Get("GamePath", ""); } }
    public static bool Accepted { get { return Get("Accepted", "0") == "1"; } }
    public static bool Installed { get { return File.Exists(Dir + "Aladdin.exe") && Directory.Exists(Dir + "wads"); } }

    public static string Get(string name, string fallback)
    {
        using (var k = Registry.CurrentUser.OpenSubKey(OwnPath))
            return k == null ? fallback : (string)k.GetValue(name, fallback);
    }

    public static void Set(string name, string value)
    {
        using (var k = Registry.CurrentUser.CreateSubKey(OwnPath)) k.SetValue(name, value);
    }

    static void Copy(string from, string to)
    {
        Directory.CreateDirectory(to);
        foreach (var f in Directory.GetFiles(from))
        {
            var target = System.IO.Path.Combine(to, System.IO.Path.GetFileName(f));
            // Spielstaende nie ueberschreiben
            var name = System.IO.Path.GetFileName(f).ToLowerInvariant();
            if (name.StartsWith("slots.") && File.Exists(target)) continue;
            if (name == "aladdin.exe") continue;
            if (File.Exists(target)) File.SetAttributes(target, FileAttributes.Normal);
            File.Copy(f, target, true);
            File.SetAttributes(target, FileAttributes.Normal);
        }
        foreach (var d in Directory.GetDirectories(from))
            Copy(d, System.IO.Path.Combine(to, System.IO.Path.GetFileName(d)));
    }

    static string PowerShell(string command, string isoPath)
    {
        var psi = new ProcessStartInfo("powershell.exe", "-NoProfile -NonInteractive -Command \"" + command + "\"");
        psi.UseShellExecute = false; psi.RedirectStandardOutput = true; psi.CreateNoWindow = true;
        psi.EnvironmentVariables["ALADDIN_ISO"] = isoPath; // Pfad nicht in die Befehlszeile setzen
        using (var p = Process.Start(psi))
        {
            var text = p.StandardOutput.ReadToEnd().Trim();
            p.WaitForExit();
            if (p.ExitCode != 0) throw new IOException("Das ISO-Abbild konnte nicht geöffnet werden.");
            return text;
        }
    }

    public static void InstallFromIso(string iso, Action<string> report)
    {
        var mounted = PowerShell("(Get-DiskImage -ImagePath $env:ALADDIN_ISO).Attached", iso) == "True";
        if (!mounted) PowerShell("Mount-DiskImage -ImagePath $env:ALADDIN_ISO -Access ReadOnly | Out-Null", iso);
        try
        {
            var letter = PowerShell("(Get-DiskImage -ImagePath $env:ALADDIN_ISO | Get-Volume).DriveLetter", iso);
            if (letter.Length != 1) throw new IOException("Kein Laufwerk für das ISO-Abbild gefunden.");
            InstallFrom(letter + ":\\", report);
        }
        finally { if (!mounted) PowerShell("Dismount-DiskImage -ImagePath $env:ALADDIN_ISO | Out-Null", iso); }
    }

    /* Unsere Technik sitzt an festen Stellen im Programm, deshalb nur mit genau dieser Ausgabe */
    const uint KnownBuild = 0x39F73E2B;

    static uint Build(string exe)
    {
        using (var r = new BinaryReader(File.Open(exe, FileMode.Open, FileAccess.Read, FileShare.Read)))
        {
            if (r.BaseStream.Length < 0x200) return 0;
            r.BaseStream.Position = 0x3C; uint pe = r.ReadUInt32();
            if (pe + 12 > r.BaseStream.Length) return 0;
            r.BaseStream.Position = pe + 8; return r.ReadUInt32();
        }
    }

    /* Ordner mit der Aladdin.exe suchen: der gewaehlte selbst, der einer entpackten CD oder knapp darunter */
    static string FindExe(string dir, int depth)
    {
        if (File.Exists(System.IO.Path.Combine(dir, "Aladdin.exe"))) return dir;
        if (depth == 0) return null;
        string[] subs;
        try { subs = Directory.GetDirectories(dir); } catch (Exception) { return null; }
        foreach (var d in subs)
        {
            var hit = FindExe(d, depth - 1);
            if (hit != null) return hit;
        }
        return null;
    }

    /* Liest nur aus dem gewaehlten Ordner. Gespielt wird mit der Kopie im Ordner "Spiel". */
    public static void InstallFrom(string chosen, Action<string> report)
    {
        string cdHd = System.IO.Path.Combine(chosen, @"Setup\Aladdin\HD");
        string src = File.Exists(System.IO.Path.Combine(cdHd, "Aladdin.exe")) ? cdHd : FindExe(chosen, 3);
        if (src == null) throw new IOException("In diesem Ordner ist keine Aladdin.exe.");
        if (Build(System.IO.Path.Combine(src, "Aladdin.exe")) != KnownBuild)
            throw new IOException("Diese Ausgabe wird nicht unterstützt, nur die deutsche PC-Version von \"Nasiras Rache\".");
        if (System.IO.Path.GetFullPath(src).TrimEnd('\\').Equals(Dir.TrimEnd('\\'), StringComparison.OrdinalIgnoreCase)) return;

        // auf der CD liegen die Spieldaten neben dem Programm im Ordner "CD"
        string data = System.IO.Path.Combine(System.IO.Path.GetDirectoryName(src.TrimEnd('\\')) ?? src, "CD");
        bool split = !Directory.Exists(System.IO.Path.Combine(src, "wads"));
        if (split && !Directory.Exists(System.IO.Path.Combine(data, "wads")))
            throw new IOException("Hier fehlen die Spieldaten (Ordner \"wads\"). Bitte CD oder ISO wählen.");
        report("Dateien werden kopiert, bitte warten …");
        if (File.Exists(Dir + "Aladdin.exe")) File.Delete(Dir + "Aladdin.exe");
        if (split) Copy(data, Dir);
        Copy(src, Dir);
        File.Copy(System.IO.Path.Combine(src, "Aladdin.exe"), Dir + "Aladdin.exe", true);      // zuletzt: erst jetzt gilt es als eingerichtet
        File.SetAttributes(Dir + "Aladdin.exe", FileAttributes.Normal);
    }

    public static string FindDisc()
    {
        foreach (var d in DriveInfo.GetDrives())
            if (d.DriveType == DriveType.CDRom && d.IsReady && File.Exists(d.Name + @"Setup\Aladdin\HD\Aladdin.exe"))
                return d.Name;
        return null;
    }

    public static void ApplyFixes(bool borderless, int width, int height)
    {
        // Fix-DLL: Original bleibt als aal_orig.dll erhalten
        if (!File.Exists(Dir + "aal_orig.dll")) File.Move(Dir + "aal.dll", Dir + "aal_orig.dll");
        using (var res = Assembly.GetExecutingAssembly().GetManifestResourceStream("aal.dll"))
        using (var f = File.Create(Dir + "aal.dll")) res.CopyTo(f);
        foreach (string pic in new[] { "start.png", "portrait.png" }) {      // eigene Bilder des Nutzers, falls vorhanden
            string from = System.IO.Path.Combine(Home, pic);
            if (File.Exists(from)) File.Copy(from, Dir + pic, true);
        }
        foreach (string dll in Updater.VoodooFiles) File.Copy(System.IO.Path.Combine(Updater.VoodooDir, dll), Dir + dll, true);
        // CaptureMouse aus: die Maus bedient die Menues und darf das Fenster verlassen
        File.WriteAllText(Dir + "dgVoodoo.conf", string.Join("\r\n", new[] {
            "Version = 0x287", "",
            "[General]", "OutputAPI = bestavailable", "FullScreenMode = false",
            "ScalingMode = stretched_ar", "KeepWindowAspectRatio = true", "CaptureMouse = false", "",
            "[GeneralExt]", "WindowedAttributes = " + (borderless ? "borderless, fullscreensize" : ""), "",
            "[DirectX]", "AppControlledScreenMode = false", "DisableAltEnterToToggleScreenMode = true",
            "dgVoodooWatermark = false", "Resolution = unforced", "" }));

        using (var k = Registry.CurrentUser.CreateSubKey(RegPath))
        {
            k.SetValue("HDPath", Dir); k.SetValue("CDPath", Dir); k.SetValue("InstallPath", Dir);
            k.SetValue("ScreenW", width.ToString()); k.SetValue("ScreenH", height.ToString());
            k.SetValue("ScreenBPP", "32");
        }
    }

    public static Process Start()
    {
        var psi = new ProcessStartInfo(Dir + "Aladdin.exe");
        psi.WorkingDirectory = Dir; psi.UseShellExecute = false;
        return Process.Start(psi);
    }
}

static class Ui
{
    public static Brush Hex(string s) { return (Brush)new BrushConverter().ConvertFromString(s); }

    public static TextBlock Text(string t, double size, Brush color)
    {
        return new TextBlock { Text = t, FontSize = size, Foreground = color, FontFamily = new FontFamily("Segoe UI") };
    }

    public static T At<T>(Canvas c, T e, double x, double y) where T : UIElement
    {
        Canvas.SetLeft(e, x); Canvas.SetTop(e, y); c.Children.Add(e); return e;
    }

    public static BitmapImage LoadArt()
    {
        foreach (var name in new[] { "art.png", "art.jpg" })
        {
            var file = System.IO.Path.Combine(Game.Home, name);
            if (!File.Exists(file)) continue;
            try
            {
                var img = new BitmapImage();
                img.BeginInit(); img.CacheOption = BitmapCacheOption.OnLoad; img.UriSource = new Uri(file); img.EndInit();
                return img;
            }
            catch (Exception) { }
        }
        return null;
    }

    /* Titelbild (oder eigene Nachtkulisse) in der gewuenschten Groesse */
    public static FrameworkElement Art(double w, double h)
    {
        var art = LoadArt();
        if (art != null)
            return new Image { Source = art, Width = w, Height = h, Stretch = Stretch.UniformToFill };

        var c = new Canvas { Width = w, Height = h, ClipToBounds = true };
        At(c, new Image { Source = Dunes((int)w, (int)h), Width = w, Height = h }, 0, 0);
        var gold = new LinearGradientBrush(Color.FromRgb(255, 236, 176), Color.FromRgb(240, 158, 46), 90);
        var t = Text("AladdinCore", h * 0.16, gold); t.FontFamily = new FontFamily("Palatino Linotype"); t.FontWeight = FontWeights.Bold;
        t.Effect = new System.Windows.Media.Effects.DropShadowEffect { BlurRadius = 26, ShadowDepth = 0, Color = Color.FromRgb(20, 6, 32), Opacity = 0.9 };
        At(c, t, w * 0.055, h * 0.13);
        At(c, Text("Nasiras Rache, neu belebt für heutiges Windows", h * 0.036, Hex("#F3E6D8")), w * 0.06, h * 0.355);
        return c;
    }

    static double Ridge(int k, double x)
    {
        double[] mid = { 0.66, 0.76, 0.88 }, size = { 0.055, 0.075, 0.07 };
        return mid[k] + size[k] * (Math.Sin(x * (2.1 + k) + k * 2.3 + 0.6) + 0.45 * Math.Sin(x * (4.7 + k) + k * 1.1));
    }
    static double Unit(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

    /* Selbst gerechnete Wuestennacht, dieselbe wie auf dem Startbildschirm im Spiel */
    static BitmapSource Dunes(int w, int h)
    {
        double[][] col = { new[] { .36, .17, .33 }, new[] { .52, .25, .24 }, new[] { .30, .12, .17 } };
        var px = new byte[w * h * 4];
        double mu = (double)w / h * 0.78;
        for (int x = 0; x < w; x++)
        {
            double u = (double)x / h;
            for (int y = 0; y < h; y++)
            {
                double v = (double)y / h, t = Unit(v / 0.72), dx = u - mu, dy = v - 0.24, d = Math.Sqrt(dx * dx + dy * dy), halo = Math.Exp(-d * 5);
                double[] o = { .07 + .80 * t * t * t + .22 * halo, .05 + .36 * t * t * t + .18 * halo, .20 + .16 * t + .12 * halo };
                double cut = Math.Sqrt((dx + .032) * (dx + .032) + (dy + .018) * (dy + .018));
                double moon = Unit((0.085 - d) * h) * Unit((cut - 0.076) * h);
                o[0] += (1 - o[0]) * moon; o[1] += (.92 - o[1]) * moon; o[2] += (.72 - o[2]) * moon;
                for (int k = 0; k < 3; k++)
                {
                    double top = Ridge(k, u), cover = Unit((v - top) * h);
                    if (cover <= 0) continue;
                    double l = .55 + .75 * Unit(.5 + (Ridge(k, u + .01) - top) * 40) * Math.Exp(-(v - top) * 7);
                    for (int i = 0; i < 3; i++) o[i] += (col[k][i] * l - o[i]) * cover;
                }
                int p = (y * w + x) * 4;
                px[p] = (byte)(Unit(o[2]) * 255); px[p + 1] = (byte)(Unit(o[1]) * 255); px[p + 2] = (byte)(Unit(o[0]) * 255); px[p + 3] = 255;
            }
        }
        var rnd = new Random(7);
        for (int i = 0; i < 170; i++)
        {
            int x = rnd.Next(w), y = (int)(rnd.NextDouble() * rnd.NextDouble() * h * 0.55), p = (y * w + x) * 4; double s = .3 + .7 * rnd.NextDouble();
            double a = (double)x / h - mu, b = (double)y / h - 0.24;
            if (a * a + b * b < 0.011) continue;
            for (int c = 0; c < 3; c++) px[p + c] += (byte)((245 - px[p + c]) * s);
        }
        var bmp = BitmapSource.Create(w, h, 96, 96, PixelFormats.Bgra32, null, px, w * 4);
        bmp.Freeze();
        return bmp;
    }

    const string ChipStyle = @"<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='RadioButton'>
  <Setter Property='Cursor' Value='Hand'/><Setter Property='Foreground' Value='#D9D5EE'/><Setter Property='FontSize' Value='13'/>
  <Setter Property='Template'><Setter.Value><ControlTemplate TargetType='RadioButton'>
    <Border x:Name='b' CornerRadius='16' Padding='15,7' Margin='0,0,8,0' Background='#1AFFFFFF' BorderThickness='1' BorderBrush='#26FFFFFF'>
      <ContentPresenter HorizontalAlignment='Center'/></Border>
    <ControlTemplate.Triggers>
      <Trigger Property='IsMouseOver' Value='True'><Setter TargetName='b' Property='Background' Value='#33FFFFFF'/></Trigger>
      <Trigger Property='IsChecked' Value='True'><Setter TargetName='b' Property='Background' Value='#FFD36B'/><Setter TargetName='b' Property='BorderBrush' Value='#FFD36B'/><Setter Property='Foreground' Value='#2A1030'/><Setter Property='FontWeight' Value='SemiBold'/></Trigger>
    </ControlTemplate.Triggers>
  </ControlTemplate></Setter.Value></Setter>
</Style>";

    const string PlayStyle = @"<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='Button'>
  <Setter Property='Cursor' Value='Hand'/>
  <Setter Property='Template'><Setter.Value><ControlTemplate TargetType='Button'>
    <Border x:Name='b' CornerRadius='12'>
      <Border.Background><LinearGradientBrush StartPoint='0,0' EndPoint='0,1'><GradientStop Color='#FFE08A' Offset='0'/><GradientStop Color='#F0A62E' Offset='1'/></LinearGradientBrush></Border.Background>
      <ContentPresenter HorizontalAlignment='Center' VerticalAlignment='Center'/></Border>
    <ControlTemplate.Triggers>
      <Trigger Property='IsMouseOver' Value='True'><Setter TargetName='b' Property='Opacity' Value='0.9'/></Trigger>
      <Trigger Property='IsEnabled' Value='False'><Setter TargetName='b' Property='Opacity' Value='0.45'/></Trigger>
    </ControlTemplate.Triggers>
  </ControlTemplate></Setter.Value></Setter>
</Style>";

    const string SmallStyle = @"<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='Button'>
  <Setter Property='Cursor' Value='Hand'/><Setter Property='Foreground' Value='#D9D5EE'/><Setter Property='FontSize' Value='13'/>
  <Setter Property='Template'><Setter.Value><ControlTemplate TargetType='Button'>
    <Border x:Name='b' CornerRadius='8' Padding='15,7' Background='#1AFFFFFF' BorderThickness='1' BorderBrush='#66FFD36B'>
      <ContentPresenter HorizontalAlignment='Center'/></Border>
    <ControlTemplate.Triggers>
      <Trigger Property='IsMouseOver' Value='True'><Setter TargetName='b' Property='Background' Value='#40FFD36B'/></Trigger>
      <Trigger Property='IsEnabled' Value='False'><Setter TargetName='b' Property='Opacity' Value='0.4'/></Trigger>
    </ControlTemplate.Triggers>
  </ControlTemplate></Setter.Value></Setter>
</Style>";

    const string CaptionStyle = @"<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='Button'>
  <Setter Property='Template'><Setter.Value><ControlTemplate TargetType='Button'>
    <Border x:Name='b' Background='#66000000' CornerRadius='8' Width='34' Height='28'>
      <ContentPresenter HorizontalAlignment='Center' VerticalAlignment='Center'/></Border>
    <ControlTemplate.Triggers><Trigger Property='IsMouseOver' Value='True'><Setter TargetName='b' Property='Background' Value='#CC7A2038'/></Trigger></ControlTemplate.Triggers>
  </ControlTemplate></Setter.Value></Setter>
</Style>";

    public static Style Chip { get { return (Style)XamlReader.Parse(ChipStyle); } }
    public static Style Play { get { return (Style)XamlReader.Parse(PlayStyle); } }
    public static Style Small { get { return (Style)XamlReader.Parse(SmallStyle); } }
    public static Style Caption { get { return (Style)XamlReader.Parse(CaptionStyle); } }
}

/* Ladebild ueber dem Spielfenster, bis das Startmenue steht. Nimmt nie den Fokus. */
class Splash : Window
{
    const int GWL_EXSTYLE = -20, WS_EX_TOOLWINDOW = 0x80, WS_EX_NOACTIVATE = 0x8000000;
    static readonly IntPtr TopMost = new IntPtr(-1);
    readonly int px, py, pw, ph;
    readonly DispatcherTimer timer = new DispatcherTimer();
    readonly Stopwatch watch = Stopwatch.StartNew();
    bool closing;

    public Splash(bool borderless, int width, int height, Process game, EventWaitHandle menu)
    {
        WindowStyle = WindowStyle.None; ResizeMode = ResizeMode.NoResize; ShowInTaskbar = false;
        ShowActivated = false; Topmost = true; Background = Brushes.Black;
        Title = "Aladdin wird geladen";

        if (borderless) { px = 0; py = 0; pw = Native.GetSystemMetrics(0); ph = Native.GetSystemMetrics(1); }
        else
        {
            // genau dort, wo das Spielfenster entsteht: mittig auf dem Arbeitsbereich
            var r = new Native.RECT { right = width, bottom = height };
            Native.AdjustWindowRectEx(ref r, 0x00CA0000, false, 0);
            var work = new Native.RECT();
            Native.SystemParametersInfo(0x30, 0, ref work, 0);
            pw = r.right - r.left; ph = r.bottom - r.top;
            px = work.left + Math.Max(0, (work.right - work.left - pw) / 2);
            py = work.top + Math.Max(0, (work.bottom - work.top - ph) / 2);
        }
        Content = Build(1280, 1280.0 * ph / pw);

        SourceInitialized += delegate
        {
            var h = new WindowInteropHelper(this).Handle;
            Native.SetWindowLong(h, GWL_EXSTYLE, Native.GetWindowLong(h, GWL_EXSTYLE) | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE);
            Native.SetWindowPos(h, TopMost, px, py, pw, ph, 0x10);
        };

        timer.Interval = TimeSpan.FromMilliseconds(100);
        timer.Tick += delegate
        {
            // das Spiel setzt sein Fenster selbst nach vorn: Ladebild wieder darueber legen
            Native.SetWindowPos(new WindowInteropHelper(this).Handle, TopMost, 0, 0, 0, 0, 0x13);
            bool ready = menu != null && menu.WaitOne(0);
            double s = watch.Elapsed.TotalSeconds;
            if ((ready && s > 2.5) || s > 25 || (game != null && game.HasExited)) FadeOut();
        };
        timer.Start();
    }

    void FadeOut()
    {
        if (closing) return;
        closing = true;
        var a = new DoubleAnimation(0, TimeSpan.FromMilliseconds(450));
        a.Completed += delegate { timer.Stop(); Close(); };
        ((UIElement)Content).BeginAnimation(OpacityProperty, a);
        BeginAnimation(OpacityProperty, a);
    }

    public static FrameworkElement Build(double w, double h)
    {
        var c = new Canvas { Width = w, Height = h, ClipToBounds = true, Background = Brushes.Black };
        var art = Ui.Art(w, h);
        var zoom = new ScaleTransform(1, 1, w * 0.55, h * 0.4);
        art.RenderTransform = zoom;
        var grow = new DoubleAnimation(1.0, 1.09, TimeSpan.FromSeconds(12)) { EasingFunction = new SineEase { EasingMode = EasingMode.EaseOut } };
        zoom.BeginAnimation(ScaleTransform.ScaleXProperty, grow);
        zoom.BeginAnimation(ScaleTransform.ScaleYProperty, grow);
        c.Children.Add(art);

        var shade = new Rectangle { Width = w, Height = h * 0.42 };
        shade.Fill = new LinearGradientBrush(Color.FromArgb(0, 0, 0, 0), Color.FromArgb(235, 8, 4, 20), 90);
        Ui.At(c, shade, 0, h * 0.58);

        var load = Ui.Text("WIRD GELADEN", h * 0.022, Ui.Hex("#FFD36B"));
        load.FontWeight = FontWeights.SemiBold; load.Width = w * 0.3; load.TextAlignment = TextAlignment.Right;
        Ui.At(c, load, w * 0.65, h * 0.9 - h * 0.05);

        // schmaler Ladebalken mit wanderndem Lichtstreifen
        double bw = w * 0.3, bh = Math.Max(4, h * 0.007);
        var track = new Canvas { Width = bw, Height = bh, ClipToBounds = true, Background = Ui.Hex("#40FFFFFF") };
        var glow = new Rectangle { Width = bw * 0.45, Height = bh };
        var g = new LinearGradientBrush { StartPoint = new Point(0, 0), EndPoint = new Point(1, 0) };
        g.GradientStops.Add(new GradientStop(Color.FromArgb(0, 255, 211, 107), 0));
        g.GradientStops.Add(new GradientStop(Color.FromRgb(255, 226, 140), 0.6));
        g.GradientStops.Add(new GradientStop(Color.FromArgb(0, 255, 211, 107), 1));
        glow.Fill = g;
        track.Children.Add(glow);
        glow.BeginAnimation(Canvas.LeftProperty, new DoubleAnimation(-bw * 0.45, bw, TimeSpan.FromSeconds(1.3)) { RepeatBehavior = RepeatBehavior.Forever });
        Ui.At(c, track, w * 0.65, h * 0.9);

        return new Viewbox { Child = c, Stretch = Stretch.Fill };
    }
}

