// "Players online: N" under the header's credits: how many launchers are in the online lobby right now, from its public
// /status page ({"online":17,...}). Asked when the launcher opens and every 10 minutes while it's in front of the player;
// the request carries nothing about this PC or player. Offline, a red line says so; if only the lobby doesn't answer,
// a grey one, and everything else works the same.
using System;
using System.Collections.Generic;
using System.Net.Http;
using System.Net.NetworkInformation;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace CsnzLauncher
{
    static class OnlineCount
    {
        const string Url = "https://csnz-revived-lobby.elserbe.workers.dev/status";
        const int Every = 10 * 60 * 1000;

        public static void Start(Form form, Header header)
        {
            var timer = new Timer { Interval = Every };
            timer.Tick += async (s, e) => { if (form.Visible && form.WindowState != FormWindowState.Minimized) await Ask(form, header); };
            form.FormClosed += (s, e) => timer.Dispose();
            timer.Start();
            _ = Ask(form, header);
        }

        static async Task Ask(Form form, Header header)
        {
            int n = -1;
            bool network = NetworkInterface.GetIsNetworkAvailable();
            if (network)
                try
                {
                    System.Net.ServicePointManager.SecurityProtocol |= System.Net.SecurityProtocolType.Tls12;
                    using (var c = new HttpClient { Timeout = TimeSpan.FromSeconds(10), MaxResponseContentBufferSize = 4096 })
                    {
                        c.DefaultRequestHeaders.UserAgent.ParseAdd("CSNZ-Revived-Launcher/" + Paths.LauncherVersion);
                        if (MiniJson.Parse(await c.GetStringAsync(Url)) is Dictionary<string, object> d && d.TryGetValue("online", out var v))
                            n = Convert.ToInt32(v);
                    }
                }
                catch { }
            if (form.IsDisposed)
                return;
            if (!network)
                header.SetOnline(Lang.T("You're offline: statistics disabled"), true);
            else
                header.SetOnline(n < 0 ? Lang.T("Players online: not available now") : Lang.F("Players online: {0}", n), false);
        }
    }
}
