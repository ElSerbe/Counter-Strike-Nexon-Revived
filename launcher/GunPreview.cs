// The weapon in hand as the settings of "Crosshair and camera" leave it, while its owner walks and looks around: the game's own model, in
// first person. The same sums as the game's side (mod/tools/botassist/view_weapon.inl).
using System;
using System.Drawing;
using System.IO;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace CsnzLauncher
{
    sealed class GunPreview : UserControl
    {
        static readonly (string Name, string File)[] Guns = { ("AK-47", "models/v_ak47.mdl"), ("Desert Eagle", "models/v_deagle.mdl"), ("AWP", "models/v_awp.mdl"), ("M249", "models/v_m249.mdl"), ("Seal Knife", "models/v_knife.mdl") };
        readonly string game;
        readonly ViewFile file;
        readonly GlView view = new GlView { Bounds = new Rectangle(0, 0, 330, 248) };
        readonly ComboBox gun = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, BackColor = Theme.Field, ForeColor = Theme.Text, Bounds = new Rectangle(0, 256, 330, 28) };
        readonly Label said = new Label { ForeColor = Theme.Muted, UseMnemonic = false, Bounds = new Rectangle(0, 290, 330, 40) };
        readonly Timer timer = new Timer { Interval = 16 };
        StudioModel model;
        double time;
        int token;

        public GunPreview(string game, ViewFile file)
        {
            this.game = game;
            this.file = file;
            Size = new Size(330, 330);
            BackColor = Theme.Panel;
            foreach (var g in Guns)
                gun.Items.Add(g.Name);
            gun.AccessibleName = Lang.T("Weapon");
            Controls.AddRange(new Control[] { view, gun, said });
            gun.SelectedIndexChanged += (s, e) => See();
            timer.Tick += (s, e) => Pass(timer.Interval / 1000.0);
            VisibleChanged += (s, e) =>
            {
                timer.Enabled = Visible;
                if (Visible && gun.SelectedIndex < 0)
                    gun.SelectedIndex = 0;
            };
            Disposed += (s, e) => timer.Dispose();
        }

        async void See()
        {
            int mine = ++token;
            var name = Guns[gun.SelectedIndex].File;
            said.Text = Lang.T("Loading...");
            try
            {
                var m = await Task.Run(() => GameModels.Load(game, name));
                if (mine != token || IsDisposed)
                    return;
                model = m;
                said.Text = Lang.T("Walking three seconds, then looking around. As on a screen of 4:3.");
                Pass(0);
            }
            catch (Exception ex)
            {
                if (mine == token && !IsDisposed)
                    said.Text = ex.Message;
            }
        }

        public bool Loaded => model != null;

        // (for its picture: at that moment)
        public void Stop(double seconds)
        {
            timer.Stop();
            time = seconds;
            Pass(0);
        }
        public Bitmap Seen() => GlView.Picture(view.Scene, view.Width, view.Height); // (a window's picture doesn't have what OpenGL draws)

        public void Pass(double seconds)
        {
            time += seconds;
            if (model == null)
                return;
            view.Scene = Scene(time % 6);
            view.Invalidate();
        }

        // three seconds walking, three turning from side to side
        GlScene Scene(double t)
        {
            double right = file.GunRight / 10.0, ahead = file.GunForward / 10.0, up = file.GunUp / 10.0, yaw = 0;
            double strength = Math.Max(0, Math.Min(1, Math.Min(t / 0.3, (3 - t) / 0.3))), walk = file.GunWalk / 100.0;
            if (file.GunSide)
            {
                double phase = t / 0.75 * 2 * Math.PI, side = Math.Sin(phase) * strength * walk;
                right += 0.7 * side;
                up -= 0.3 * Math.Cos(phase * 2) * strength * walk;
                yaw -= 0.6 * side;
            }
            else
            {
                double cycle = t % 0.8 / 0.8, part = cycle < 0.5 ? Math.PI * cycle / 0.5 : Math.PI + Math.PI * (cycle - 0.5) / 0.5; // cl_bobcycle, cl_bobup
                double b = 2.5 * (0.3 + 0.7 * Math.Sin(part)) * strength * walk;
                ahead += 0.4 * b;
                yaw -= 0.5 * b;
            }
            if (t > 3 && file.GunLag > 0)
            {
                double behind = 5 * Math.Sin((t - 3) / 3 * 4 * Math.PI) * file.GunLag / 100.0;
                yaw -= 0.6 * behind;
                right += 0.12 * behind;
            }
            // the model's left is the picture's right (Mirror)
            var s = new GlScene { Eye = new double[] { 0, 0, 0 }, Look = new double[] { 1, 0, 0 }, Mirror = true, Clear = Color.FromArgb(58, 66, 74) };
            s.Fov = 2 * Math.Atan(Math.Tan(file.GunFov * Math.PI / 360) * 0.75) * 180 / Math.PI;
            s.Models.Add((model, model.World(model.Pose(0, 0), StudioModel.At(ahead, right, up, -yaw)), 1));
            return s;
        }
    }
}
