// Updates ueber GitHub und dgVoodoo2 von der offiziellen Seite des Autors. Jede geladene Datei
// wird mit ihrer SHA-256-Pruefsumme verglichen, bevor sie verwendet wird.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

static class App
{
#if ALT
    public const string Version = "0.9";      // nur zum Testen der Update-Funktion
#else
    public const string Version = "1.0";
#endif
    public const string Repo = "ratchcore/AladdinCore", FileName = "AladdinCore.exe";
}

class Release
{
    public string Version, Url, Sha;

    public bool Newer
    {
        get { Version a, b; return System.Version.TryParse(Version, out a) && System.Version.TryParse(App.Version, out b) && a > b; }
    }

    // Neueste Veroeffentlichung; null ohne Netz, ohne Veroeffentlichung oder ohne Pruefsumme
    public static Release Latest()
    {
        try
        {
            using (var web = Updater.Web())
            {
                var all = (IDictionary<string, object>)new JavaScriptSerializer().DeserializeObject(
                    web.DownloadString("https://api.github.com/repos/" + App.Repo + "/releases/latest"));
                foreach (IDictionary<string, object> a in (IEnumerable)all["assets"])
                {
                    object sha; a.TryGetValue("digest", out sha);
                    string url = (string)a["browser_download_url"];
                    if ((string)a["name"] != App.FileName || sha == null || !((string)sha).StartsWith("sha256:")) continue;
                    if (!url.StartsWith("https://github.com/" + App.Repo + "/")) continue;
                    return new Release { Version = ((string)all["tag_name"]).TrimStart('v'), Url = url, Sha = ((string)sha).Substring(7) };
                }
            }
        }
        catch (Exception) { }
        return null;
    }
}

static class Updater
{
    const string VoodooUrl = "https://github.com/dege-diosg/dgVoodoo2/releases/download/v2.87.8/dgVoodoo2_87_8.zip";
    const string VoodooSha = "8f711a0cadd8d9b74a5092c2cc2805a07c5ace9940d5acd5e2eaf8007c979b9f";
    public static readonly string[] VoodooFiles = { "DDraw.dll", "D3DImm.dll" };
    public static string VoodooDir { get { return Path.Combine(Game.Home, "dgVoodoo"); } }

    public static bool HaveVoodoo
    {
        get
        {
            foreach (var f in VoodooFiles) if (!File.Exists(Path.Combine(VoodooDir, f))) return false;
            return true;
        }
    }

    public static WebClient Web()
    {
        ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
        var w = new WebClient { Encoding = Encoding.UTF8 };
        w.Headers[HttpRequestHeader.UserAgent] = "AladdinCore";
        return w;
    }

    static string Sha256(string file)
    {
        using (var s = File.OpenRead(file)) using (var h = SHA256.Create())
            return BitConverter.ToString(h.ComputeHash(s)).Replace("-", "").ToLowerInvariant();
    }

    static void Download(string url, string sha, string file, string what, Action<string> report)
    {
        using (var web = Web()) using (var src = web.OpenRead(url)) using (var dst = File.Create(file))
        {
            long total; long.TryParse(web.ResponseHeaders["Content-Length"], out total);
            var buf = new byte[1 << 16]; long done = 0; int n, shown = -1;
            while ((n = src.Read(buf, 0, buf.Length)) > 0)
            {
                dst.Write(buf, 0, n); done += n;
                int part = total > 0 ? (int)(done * 100 / total) : 0;
                if (part != shown) { shown = part; report(what + " wird geladen: " + part + " %"); }
            }
        }
        if (Sha256(file) == sha) return;
        File.Delete(file);
        throw new IOException(what + ": Die Prüfsumme stimmt nicht, die Datei wurde verworfen.");
    }

    // dgVoodoo2 uebersetzt das alte DirectX des Spiels. Wir liefern es nicht mit, sondern holen es beim Autor.
    public static void NeedVoodoo(Action<string> report)
    {
        if (HaveVoodoo) return;
        Directory.CreateDirectory(VoodooDir);
        string zip = Path.Combine(VoodooDir, "laden.tmp");
        try { Download(VoodooUrl, VoodooSha, zip, "dgVoodoo2", report); }
        catch (WebException) { throw new IOException("dgVoodoo2 konnte nicht geladen werden. Bitte Internetverbindung prüfen."); }
        using (var z = ZipFile.OpenRead(zip))
            foreach (var f in VoodooFiles)
                z.GetEntry("MS/x86/" + f).ExtractToFile(Path.Combine(VoodooDir, f), true);
        File.Delete(zip);
    }

    // Die laufende Datei darf umbenannt, aber nicht ueberschrieben werden.
    public static void Install(Release r, Action<string> report)
    {
        string self = Assembly.GetExecutingAssembly().Location, fresh = self + ".neu", old = self + ".alt";
        Download(r.Url, r.Sha, fresh, "Version " + r.Version, report);
        if (File.Exists(old)) File.Delete(old);
        File.Move(self, old);
        try { File.Move(fresh, self); } catch { File.Move(old, self); throw; }
        Process.Start(new ProcessStartInfo(self, "--aktualisiert") { UseShellExecute = false, WorkingDirectory = Game.Home });
    }

    public static void CleanUp()
    {
        try { File.Delete(Assembly.GetExecutingAssembly().Location + ".alt"); } catch (Exception) { }
    }
}
