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
using System.Windows.Documents;
using System.Windows.Input;
using System.Windows.Interop;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Shapes;
using System.Windows.Threading;
using Microsoft.Win32;

/* Ordnerauswahl von Windows; WPF bringt selbst keine mit */
static class FolderPicker
{
    [ComImport, Guid("DC1C5A9C-E88A-4dde-A5A1-60F82A20AEF7")] class Dialog { }

    [ComImport, Guid("42f85136-db7e-439c-85f1-e4075d135fc8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IFileDialog
    {
        [PreserveSig] int Show(IntPtr parent);
        void SetFileTypes(uint n, IntPtr types); void SetFileTypeIndex(uint i); void GetFileTypeIndex(out uint i);
        void Advise(IntPtr events, out uint cookie); void Unadvise(uint cookie);
        void SetOptions(uint o); void GetOptions(out uint o);
        void SetDefaultFolder(IShellItem i); void SetFolder(IShellItem i); void GetFolder(out IShellItem i); void GetCurrentSelection(out IShellItem i);
        void SetFileName([MarshalAs(UnmanagedType.LPWStr)] string s); void GetFileName([MarshalAs(UnmanagedType.LPWStr)] out string s);
        void SetTitle([MarshalAs(UnmanagedType.LPWStr)] string s); void SetOkButtonLabel([MarshalAs(UnmanagedType.LPWStr)] string s);
        void SetFileNameLabel([MarshalAs(UnmanagedType.LPWStr)] string s);
        void GetResult(out IShellItem i);
    }

    [ComImport, Guid("43826D1E-E718-42EE-BC55-A1E261C37BFE"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IShellItem
    {
        void BindToHandler(IntPtr c, ref Guid h, ref Guid r, out IntPtr p); void GetParent(out IShellItem i);
        void GetDisplayName(uint kind, [MarshalAs(UnmanagedType.LPWStr)] out string s);
    }

    public static string Ask(Window owner, string title)
    {
        var d = (IFileDialog)new Dialog();
        uint o; d.GetOptions(out o); d.SetOptions(o | 0x20 | 0x40);      // nur Ordner, nur echte Pfade
        d.SetTitle(title); d.SetOkButtonLabel("Diesen Ordner verwenden");
        if (d.Show(new WindowInteropHelper(owner).Handle) != 0) return null;
        IShellItem i; d.GetResult(out i);
        string path; i.GetDisplayName(0x80058000, out path);
        return path;
    }
}

class LauncherWindow : Window
{
    const double W = 1100, ArtH = 560, BarH = 190;

    readonly StackPanel modes = new StackPanel { Orientation = Orientation.Horizontal };
    readonly StackPanel sizes = new StackPanel { Orientation = Orientation.Horizontal };
    readonly Button play = new Button();
    readonly Button pick = new Button(), disc = new Button(), update = new Button();
    readonly TextBlock status = new TextBlock(), path = new TextBlock(), version;
    readonly CheckBox own = new CheckBox();
    bool window, busy;
    Release release;

    public LauncherWindow()
    {
        Title = "AladdinCore";
        WindowStyle = WindowStyle.None; ResizeMode = ResizeMode.CanMinimize;
        WindowStartupLocation = WindowStartupLocation.CenterScreen;
        SizeToContent = SizeToContent.WidthAndHeight;
        Background = Ui.Hex("#120B24");

        var canvas = new Canvas { Width = W, Height = ArtH + BarH, ClipToBounds = true, Background = Ui.Hex("#120B24") };
        canvas.Children.Add(Ui.Art(W, ArtH));
        var fade = new Rectangle { Width = W, Height = 40, IsHitTestVisible = false };
        fade.Fill = new LinearGradientBrush(Color.FromArgb(0, 18, 11, 36), Color.FromRgb(18, 11, 36), 90);
        Ui.At(canvas, fade, 0, ArtH - 39);

        Ui.At(canvas, Caption("—", delegate { WindowState = WindowState.Minimized; }), W - 84, 10);
        Ui.At(canvas, Caption("✕", delegate { Close(); }), W - 44, 10);
        Ui.At(canvas, Notice(), 32, ArtH - 158);

        var soft = Ui.Hex("#9D95C4");
        Ui.At(canvas, Ui.Text("SPIELPFAD", 11, soft), 32, ArtH + 24);
        path.FontSize = 13; path.Width = 340; path.TextTrimming = TextTrimming.CharacterEllipsis; path.FontFamily = new FontFamily("Segoe UI");
        Ui.At(canvas, path, 130, ArtH + 21);
        Small(pick, "Ordner wählen", OnPick); Ui.At(canvas, pick, 484, ArtH + 14);
        Small(disc, "CD oder ISO", OnDisc); Ui.At(canvas, disc, 620, ArtH + 14);
        Ui.At(canvas, Ui.Text("ANZEIGE", 11, soft), 32, ArtH + 68);
        Ui.At(canvas, modes, 130, ArtH + 60);
        Ui.At(canvas, Ui.Text("AUFLÖSUNG", 11, soft), 32, ArtH + 112);
        Ui.At(canvas, sizes, 130, ArtH + 104);

        status.FontSize = 12; status.Foreground = Ui.Hex("#D9D5EE"); status.Width = 720; status.TextTrimming = TextTrimming.CharacterEllipsis;
        Ui.At(canvas, status, 32, ArtH + 156);
        version = Ui.Text("Version " + App.Version, 11, soft); version.Width = 240; version.TextAlignment = TextAlignment.Center;
        Ui.At(canvas, version, W - 272, ArtH + 126);
        Small(update, "", OnUpdate); update.Width = 240; update.Visibility = Visibility.Collapsed; update.Foreground = Ui.Hex("#FFD36B");
        Ui.At(canvas, update, W - 272, ArtH + 146);

        play.Style = Ui.Play; play.Width = 240; play.Height = 78; play.FontSize = 25; play.FontWeight = FontWeights.Bold;
        play.Foreground = Ui.Hex("#2A1030"); play.IsDefault = true; play.Content = "SPIELEN";
        play.Click += delegate { try { Launch(); } catch (Exception ex) { Fail(ex); } };
        Ui.At(canvas, play, W - 272, ArtH + 36);

        window = Game.Get("Mode", "0") == "1";
        AddChip(modes, "mode", "Randloses Vollbild", !window, delegate { window = false; FillSizes(); });
        AddChip(modes, "mode", "Fenster", window, delegate { window = true; FillSizes(); });
        FillSizes();

        MouseLeftButtonDown += delegate(object s, MouseButtonEventArgs e) { if (e.GetPosition(canvas).Y < ArtH) DragMove(); };
        Content = canvas;
        Refresh();
        Loaded += delegate { CheckUpdate(); };
    }

    /* Rechtlicher Hinweis, immer sichtbar. Ohne Haken laesst sich weder einrichten noch spielen. */
    FrameworkElement Notice()
    {
        var text = Ui.Text("", 13, Brushes.White); text.TextWrapping = TextWrapping.Wrap; text.Width = 610; text.LineHeight = 19;
        text.Inlines.Add(new Run("Inoffizielles Fanprojekt, keine Kooperation mit Disney. ") { FontWeight = FontWeights.Bold, Foreground = Ui.Hex("#FFD36B") });
        text.Inlines.Add(new Run("Alle Rechte an Aladdin und am Spiel liegen bei Disney. Das Spiel ist nicht enthalten: Du musst es selbst legal besitzen."));
        own.Content = Ui.Text("Ich habe das gelesen und besitze das Spiel legal.", 13, Brushes.White);
        own.Margin = new Thickness(0, 9, 0, 0); own.Cursor = Cursors.Hand; own.IsChecked = Game.Accepted; own.VerticalContentAlignment = VerticalAlignment.Center;
        RoutedEventHandler change = delegate { Game.Set("Accepted", own.IsChecked == true ? "1" : "0"); Refresh(); };
        own.Checked += change; own.Unchecked += change;
        var box = new StackPanel(); box.Children.Add(text); box.Children.Add(own);
        return new Border { Child = box, Padding = new Thickness(16, 12, 16, 13), CornerRadius = new CornerRadius(10), Background = Ui.Hex("#D9120B24"),
                            BorderBrush = Ui.Hex("#FFD36B"), BorderThickness = new Thickness(1.5) };
    }

    static Button Caption(string glyph, RoutedEventHandler click)
    {
        var b = new Button { Style = Ui.Caption, Content = Ui.Text(glyph, 13, Brushes.White) };
        b.Click += click;
        return b;
    }

    static void Small(Button b, string text, RoutedEventHandler click)
    {
        b.Style = Ui.Small; b.Content = text; b.Click += click;
    }

    static RadioButton AddChip(Panel p, string group, string text, bool on, RoutedEventHandler check)
    {
        var r = new RadioButton { Style = Ui.Chip, GroupName = group, Content = text, IsChecked = on, Tag = text };
        r.Checked += check;
        p.Children.Add(r);
        return r;
    }

    /* Fenster: nur Groessen, die kleiner als der Desktop sind. Vollbild: Renderaufloesung. */
    void FillSizes()
    {
        int dw = Native.GetSystemMetrics(0), dh = Native.GetSystemMetrics(1);
        var list = new List<string>();
        if (!window) list.Add(dw + " x " + dh);
        var candidates = window
            ? new[] { "800 x 600", "1024 x 576", "1280 x 720", "1280 x 960", "1600 x 900", "1920 x 1080" }
            : new[] { "1920 x 1080", "1600 x 900", "1280 x 720", "1280 x 960" };
        foreach (var s in candidates)
        {
            var p = Parse(s);
            if (p[0] < dw && p[1] < dh && !list.Contains(s)) list.Add(s);
        }
        var key = window ? "WindowResolution" : "Resolution";
        if (list.Count == 0) list.Add("800 x 600");
        var chosen = Game.Get(key, window ? "1280 x 720" : list[0]);
        if (!list.Contains(chosen)) chosen = list[0];
        sizes.Children.Clear();
        foreach (var s in list)
            AddChip(sizes, window ? "wsize" : "size", s, s == chosen, delegate { });
    }

    static int[] Parse(string s)
    {
        var p = s.Split('x');
        return new[] { int.Parse(p[0].Trim()), int.Parse(p[1].Trim()) };
    }

    string Size()
    {
        foreach (RadioButton r in sizes.Children) if (r.IsChecked == true) return (string)r.Tag;
        return (string)((RadioButton)sizes.Children[0]).Tag;
    }

    void Refresh()
    {
        bool ok = own.IsChecked == true, ready = Game.Installed;
        path.Text = ready ? (Game.Folder == "" ? "Eingerichtet" : Game.Folder) : "Noch nicht gewählt";
        path.ToolTip = Game.Folder == "" ? null : Game.Folder;
        path.Foreground = ready ? Brushes.White : Ui.Hex("#FFD36B");
        pick.IsEnabled = disc.IsEnabled = ok && !busy;
        update.IsEnabled = !busy;
        play.IsEnabled = ok && ready && !busy;
        if (busy) return;
        status.Text = !ok ? "Bitte zuerst den Hinweis oben bestätigen."
            : !ready ? "Wähle den Ordner, in dem dein Spiel installiert oder entpackt ist. Deine Originaldateien bleiben unverändert."
            : "Bereit.";
    }

    void Fail(Exception ex)
    {
        busy = false; Refresh();
        status.Text = ex is UnauthorizedAccessException
            ? "Kein Schreibzugriff. Bitte AladdinCore.exe in einen eigenen Ordner legen, nicht unter \"Programme\"."
            : "Fehler: " + ex.Message;
    }

    void Report(string text) { Dispatcher.BeginInvoke(new Action(delegate { status.Text = text; })); }

    async void Work(Action job, Action done)
    {
        busy = true; Refresh();
        try { await Task.Run(job); }
        catch (Exception ex) { Fail(ex); return; }
        busy = false; Refresh(); done();
    }

    void OnPick(object sender, RoutedEventArgs e)
    {
        var dir = FolderPicker.Ask(this, "Ordner wählen, in dem Aladdin installiert oder entpackt ist");
        if (dir != null) SetUp(dir);
    }

    void SetUp(string source)
    {
        bool iso = source.EndsWith(".iso", StringComparison.OrdinalIgnoreCase);
        Work(delegate
        {
            if (iso) Game.InstallFromIso(source, Report); else Game.InstallFrom(source, Report);
            Updater.NeedVoodoo(Report);
            Game.Set("GamePath", source);
        }, delegate { status.Text = "Fertig eingerichtet. Viel Spaß!"; });
    }

    void OnDisc(object sender, RoutedEventArgs e)
    {
        var drive = Game.FindDisc();
        if (drive != null) { SetUp(drive); return; }
        var dlg = new OpenFileDialog { Filter = "ISO-Abbild (*.iso)|*.iso", Title = "ISO-Abbild deiner eigenen CD wählen" };
        if (dlg.ShowDialog(this) == true) SetUp(dlg.FileName);
    }

    async void CheckUpdate()
    {
        version.Text = "Version " + App.Version + "  ·  suche Updates …";
        release = await Task.Run(() => Release.Latest());
        bool fresh = release != null && release.Newer;
        version.Text = "Version " + App.Version + (release == null ? "  ·  Updates gerade nicht prüfbar" : fresh ? "" : "  ·  aktuell");
        update.Content = fresh ? "Update auf " + release.Version + " installieren" : "";
        update.Visibility = fresh ? Visibility.Visible : Visibility.Collapsed;
    }

    void OnUpdate(object sender, RoutedEventArgs e)
    {
        var r = release;
        Work(delegate { Updater.Install(r, Report); }, Close);
    }

    public void Launch()
    {
        if (!Game.Accepted || !Game.Installed || busy) return;
        if (!Updater.HaveVoodoo) { Work(delegate { Updater.NeedVoodoo(Report); }, Launch); return; }
        var size = Size();
        var p = Parse(size);
        Game.Set("Mode", window ? "1" : "0");
        Game.Set(window ? "WindowResolution" : "Resolution", size);
        Game.ApplyFixes(!window, p[0], p[1]);

        // Die Fix-DLL setzt dieses Signal, sobald das Startmenue gezeichnet wird
        var menu = new EventWaitHandle(false, EventResetMode.ManualReset, "Local\\AladdinRemasterMenu");
        menu.Reset();
        var game = Game.Start();
        busy = true; Refresh(); status.Text = "Spiel läuft.";
        Native.AllowSetForegroundWindow(game.Id);
        var splash = new Splash(!window, p[0], p[1], game, menu);
        splash.Closed += delegate { menu.Dispose(); if (!game.HasExited) WindowState = WindowState.Minimized; };
        splash.Show();

        // nach dem Spielende wieder bereit sein
        var wait = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
        wait.Tick += delegate
        {
            if (!game.HasExited) return;
            wait.Stop(); busy = false; Refresh();
            WindowState = WindowState.Normal; Activate();
        };
        wait.Start();
    }

    static void Render(FrameworkElement c, int w, int h, string file)
    {
        c.Measure(new System.Windows.Size(w, h)); c.Arrange(new Rect(0, 0, w, h)); c.UpdateLayout();
        var bmp = new RenderTargetBitmap(w * 2, h * 2, 192, 192, PixelFormats.Pbgra32);
        bmp.Render(c);
        var enc = new PngBitmapEncoder(); enc.Frames.Add(BitmapFrame.Create(bmp));
        using (var f = File.Create(file)) enc.Save(f);
    }

    [STAThread]
    static int Main(string[] args)
    {
        Native.SetProcessDPIAware();
        if (args.Length == 1 && args[0] == "--aktualisiert") { Thread.Sleep(1500); Updater.CleanUp(); }
        // Hilfsschalter zum Testen: --install <ordner oder iso>, --apply <breite> <hoehe> <voll|fenster>, --shot <datei>, --play
        if (args.Length == 2 && args[0] == "--install")
        {
            Action<string> log = s => Console.WriteLine(s);
            try
            {
                if (args[1].EndsWith(".iso")) Game.InstallFromIso(args[1], log); else Game.InstallFrom(args[1], log);
                Updater.NeedVoodoo(log);
            }
            catch (Exception ex) { Console.WriteLine(ex.Message); return 1; }
            return 0;
        }
        if (args.Length == 4 && args[0] == "--apply")
        {
            Game.Set("Mode", args[3] == "fenster" ? "1" : "0");
            Game.ApplyFixes(args[3] != "fenster", int.Parse(args[1]), int.Parse(args[2]));
            return 0;
        }
        if (args.Length == 2 && args[0] == "--shot") { Render((FrameworkElement)new LauncherWindow().Content, (int)W, (int)(ArtH + BarH), args[1]); return 0; }
        var w = new LauncherWindow();
        if (args.Length == 1 && args[0] == "--play") w.Loaded += delegate { w.Launch(); };
        new Application().Run(w);
        return 0;
    }
}
