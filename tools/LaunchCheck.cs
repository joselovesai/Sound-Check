using System;
using System.Drawing;
using System.Windows.Forms;

class LaunchCheck
{
    [STAThread]
    static int Main(string[] args)
    {
        Application.EnableVisualStyles();
        using (var window = new Form())
        {
            window.Text = "SoundCheck | Windows launch check";
            window.ClientSize = new Size(460, 175);
            window.BackColor = Color.FromArgb(19, 23, 34);
            window.ForeColor = Color.White;
            window.StartPosition = FormStartPosition.CenterScreen;
            window.Controls.Add(new Label {
                Text = "SoundCheck", AutoSize = true, Location = new Point(24, 20),
                Font = new Font("Segoe UI", 19, FontStyle.Bold), ForeColor = Color.Aquamarine
            });
            window.Controls.Add(new Label {
                Text = "Windows launch check   /   " + (Environment.Is64BitProcess ? "x64" : "x86") +
                       "   /   " + Environment.ProcessorCount + " logical processors\n\n" +
                       "This test opens a window. Microphone monitoring is off.",
                Font = new Font("Segoe UI", 10), Location = new Point(26, 76), Size = new Size(416, 90)
            });
            bool shown = false;
            window.Shown += delegate {
                shown = true;
                if (Array.IndexOf(args, "--self-test") >= 0) window.Close();
            };
            Application.Run(window);
            return shown ? 0 : 1;
        }
    }
}
