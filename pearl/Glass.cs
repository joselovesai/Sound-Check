using System;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Threading;
using System.Windows.Interop;
using System.Windows.Markup;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.IO;
using System.Collections.Generic;
using F=System.Windows.Forms;
using H=System.IntPtr;
[assembly:System.Reflection.AssemblyCompany("Team SoundCheck")]
[assembly:System.Reflection.AssemblyProduct("SoundCheck")]
class Glass {
[DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern H FindWindowEx(H root,H after,string type,string text);
[DllImport("user32.dll")] static extern int GetWindowThreadProcessId(H h,out int pid);
[DllImport("user32.dll",EntryPoint="SendMessageW")] static extern H Msg(H h,int m,int a,H b);
[DllImport("user32.dll",EntryPoint="SendMessageW",CharSet=CharSet.Unicode)] static extern H Read(H h,int m,int a,StringBuilder b);
[DllImport("user32.dll",EntryPoint="SendMessageW",CharSet=CharSet.Unicode)] static extern H Put(H h,int m,int a,string b);
[DllImport("user32.dll")] static extern bool IsWindowEnabled(H h);
[DllImport("user32.dll")] static extern bool IsWindowVisible(H h);
[DllImport("user32.dll")] static extern bool GetWindowRect(H h,out System.Drawing.Rectangle rect);
[DllImport("user32.dll")] static extern bool PostMessage(H h,int m,int a,H b);
[ComImport,Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")]class Devices{}
[ComImport,InterfaceType(ComInterfaceType.InterfaceIsIUnknown),Guid("A95664D2-9614-4F35-A746-DE8DB63617E6")]interface Enumerator{void Skip();void Default(int flow,int role,out Device d);}
[ComImport,InterfaceType(ComInterfaceType.InterfaceIsIUnknown),Guid("D666063F-1587-4E43-81F1-B948E807363F")]interface Device{void Activate(ref Guid id,int ctx,H param,[MarshalAs(UnmanagedType.IUnknown)]out object obj);}
[ComImport,InterfaceType(ComInterfaceType.InterfaceIsIUnknown),Guid("C02216F6-8C67-4B5B-9D00-D008E73E0064")]interface Meter{void Peak(out float level);}
[DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(H hwnd,int attr,ref int value,int size);
static int cloak=-1;
static Meter meter;
static Window w;static Process engine;static H main,alert;static bool syncing,wasLive,closing;static F.NotifyIcon tray;
static Dictionary<string,H> items=new Dictionary<string,H>();
static T UI<T>(string id) where T:class{return (T)w.FindName(id);}
static H Find(string cls){
 H h=H.Zero;int id;while((h=FindWindowEx(H.Zero,h,cls,null))!=H.Zero){GetWindowThreadProcessId(h,out id);if(id==engine.Id)return h;}return H.Zero;}
static void Bind(string cls,string names){
 H h=H.Zero;foreach(var name in names.Split(' ')){h=FindWindowEx(main,h,cls,null);if(h==H.Zero) throw new Exception("Missing "+name);items[name]=h;}}
static string Text(string id){
 H h=items[id];int n=(int)Msg(h,14,0,H.Zero);var buf=new StringBuilder(n+2);Read(h,13,n+2,buf);return buf.ToString();}
static void Click(string id){if(IsWindowEnabled(items[id]))Msg(items[id],245,0,H.Zero);}
static void Combo(string id){
 var box=UI<ComboBox>(id);var h=items[id];int count=(int)Msg(h,326,0,H.Zero);
 if(count!=box.Items.Count){box.Items.Clear();for(int j=0;j<count;j++){var buf=new StringBuilder(4096);Read(h,328,j,buf);box.Items.Add(buf.ToString());}}
 box.SelectedIndex=(int)Msg(h,327,0,H.Zero);box.IsEnabled=IsWindowEnabled(h);
}
static void Show(){w.Show();w.Topmost=true;}
static void Quit(){closing=true;w.Close();}
static double level=0;
static int tick;
static void Update(){
 if(engine.HasExited){Quit();return;}
 bool live=Text("Toggle")=="Stop monitoring", prep=Text("Toggle").Contains("Preparing");
 if((live||prep)&&!wasLive)Show();wasLive=live||prep;
 if(!w.IsVisible&&!live)return;
 float peak=0;if(live&&meter!=null)try{meter.Peak(out peak);}catch{meter=null;}
 level=Math.Max(Math.Sqrt(peak),level*.74);
 bool warn=false;System.Drawing.Rectangle rect;
 if(live&&IsWindowVisible(alert)&&GetWindowRect(alert,out rect))warn=rect.Width-rect.X>=350;
 if(live&&alert!=H.Zero&&IsWindowVisible(alert)){
 int hide=warn?0:1;
 if(cloak!=hide && DwmSetWindowAttribute(alert,13,ref hide,4)==0)cloak=hide;
 }
 var color=warn?Color.FromRgb(195,51,66):live?Color.FromRgb(10,119,103):Color.FromRgb(43,90,190);
 var brush=new SolidColorBrush(color);
 UI<System.Windows.Shapes.Ellipse>("Ring").Stroke=brush;
 UI<System.Windows.Shapes.Ellipse>("Halo").Fill=brush;UI<FrameworkElement>("Halo").Opacity=.09+level*.27;
 UI<Border>("Glow").Opacity=live?.24+.76*level:.08;
 UI<TextBlock>("State").Foreground=brush;
 UI<TextBlock>("State").Text=prep?"Preparing...":warn?"Check the audio":live?"Monitoring":"Ready";
 UI<TextBlock>("Status").Text=warn?"Review this line":live?"Live   ·   Alt+S":"Offline   ·   Alt+S";
 UI<TextBlock>("Status").Foreground=brush;
 var cells=UI<StackPanel>("Meter").Children;
 for(int j=0;j<11;j++){var cell=(Border)cells[j];cell.Background=brush;cell.Height=3+(live?2:7)*(1-Math.Abs(j-5)*.16)*(1+.65*Math.Sin(j*2.6))+level*39*(1-Math.Abs(j-5)*.13)*(.65+.35*Math.Sin(j*1.8+tick*.4));}
 if(++tick%3!=1)return;
 syncing=true;
 foreach(string id in new[]{"Toggle","Replay","Ask","Voice","Play"}){
 var b=UI<Button>(id);b.IsEnabled=IsWindowEnabled(items[id]);if(id!="Play")b.Content=Text(id).Replace("Replay buffer","Replay");}
 foreach(string id in new[]{"Auto","Boost"}){var b=UI<CheckBox>(id);b.IsChecked=Msg(items[id],240,0,H.Zero)!=H.Zero;b.IsEnabled=IsWindowEnabled(items[id]);}
 Combo("Mic");Combo("Flags");
 string words=Text("Transcript");var t=UI<TextBox>("Transcript");
 if(t.Text!=words){t.Text=words;t.ScrollToEnd();}
 string line=words.Trim().Replace("\r"," ").Replace("\n"," ");
 UI<TextBlock>("Snippet").Text=line.Length==0?(live?"Waiting for speech...":"Alt+S to start"):line.Substring(Math.Max(0,line.Length-39));
 string reply=Text("Answer");
 UI<TextBlock>("Answer").Text=reply.StartsWith("Ask me:")?"Try asking “Should I repeat anything?”":reply;
 var f=UI<ComboBox>("Flags");
 UI<TextBlock>("Tip").Text=warn?"Check the live warning. Repeat the line if needed.":live?"Listening for changes. Stop to review flagged clips.":f.SelectedIndex>=0?f.SelectedItem.ToString():"Start monitoring to check your audio.";
 syncing=false;
}
[STAThread] static void Main(string[] args){
 string dir=AppDomain.CurrentDomain.BaseDirectory;
 using(var stream=typeof(Glass).Assembly.GetManifestResourceStream("Panel.xaml"))w=(Window)XamlReader.Load(stream);
 w.Icon=System.Windows.Media.Imaging.BitmapFrame.Create(new Uri(Path.Combine(dir,"SoundCheck.ico")));
 w.Left=Math.Max(0,(SystemParameters.WorkArea.Width-782)/2);w.Top=25;
 var info=new ProcessStartInfo(Path.Combine(dir,"Engine\\SoundCheck.exe")){UseShellExecute=true,WindowStyle=ProcessWindowStyle.Hidden,WorkingDirectory=Path.Combine(dir,"Engine")};
 engine=Process.Start(info);
 try{
 engine.WaitForInputIdle(10000);
 for(int i=0;i<100&&(main=Find("SoundCheckMonitor"))==H.Zero;i++)System.Threading.Thread.Sleep(50);
 if(main==H.Zero)throw new Exception("Engine unavailable");
 alert=Find("SoundCheckWarning");
 Bind("Button","Auto Toggle Replay Boost Play Times Ask Voice");
 Bind("Edit","Transcript Excerpt Question");Bind("ComboBox","Mic Flags");Bind("Static","Heading Answer");
 try{Device d;((Enumerator)new Devices()).Default(1,0,out d);object obj;Guid id=typeof(Meter).GUID;d.Activate(ref id,23,H.Zero,out obj);meter=(Meter)obj;}catch{}
 for(int i=0;i<11;i++)UI<StackPanel>("Meter").Children.Add(new Border{Width=3,Margin=new Thickness(1,0,1,0),CornerRadius=new CornerRadius(2),VerticalAlignment=VerticalAlignment.Center});
 foreach(string name in new[]{"Auto","Toggle","Replay","Boost","Play","Ask","Voice"}){
 string id=name;UI<System.Windows.Controls.Primitives.ButtonBase>(id).Click+=delegate{if(id=="Ask")Put(items["Question"],12,0,UI<TextBox>("Question").Text);Click(id);};}
 foreach(string name in new[]{"Mic","Flags"}){
 string id=name;UI<ComboBox>(id).SelectionChanged+=delegate{if(syncing)return;Msg(items[id],334,UI<ComboBox>(id).SelectedIndex,H.Zero);Msg(main,273,65536,items[id]);};}
 UI<TextBox>("Question").KeyDown+=(o,e)=>{if(e.Key==System.Windows.Input.Key.Enter)UI<Button>("Ask").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));};
 UI<Button>("Expand").Click+=delegate{var d=UI<Border>("Details");bool open=d.Visibility!=Visibility.Visible;d.Visibility=open?Visibility.Visible:Visibility.Collapsed;UI<Button>("Expand").Content=open?"\u2303":"\u2304";};
 UI<Border>("Capsule").MouseLeftButtonDown+=delegate{w.DragMove();};
 UI<Button>("Hide").Click+=delegate{if(!wasLive)w.Hide();else UI<Border>("Details").Visibility=Visibility.Collapsed;};
 UI<Button>("Quit").Click+=delegate{Quit();};
 tray=new F.NotifyIcon{Icon=new System.Drawing.Icon(Path.Combine(dir,"SoundCheck.ico")),Text="SoundCheck",Visible=true};
 tray.Click+=(o,e)=>Show();tray.ContextMenu=new F.ContextMenu(new[]{new F.MenuItem("Open SoundCheck",delegate{Show();}),new F.MenuItem("Quit SoundCheck",delegate{Quit();})});
 w.Closing+=(o,e)=>{if(!closing){e.Cancel=true;if(!wasLive)w.Hide();}};
 var timer=new DispatcherTimer{Interval=TimeSpan.FromMilliseconds(80)};timer.Tick+=delegate{Update();};timer.Start();
 Update();
 if(args.Length>0 && args[0]=="--capture-check"){
 int step=0,cycles=0;
 timer.Tick+=delegate{
 if(++cycles>210){File.AppendAllText(Path.Combine(dir,"test.txt")," timeout "+Text("Toggle"));Quit();return;}
 if(step==0&&IsWindowEnabled(items["Toggle"])){Click("Toggle");step++;}
 else if(step==1&&Text("Toggle")=="Stop monitoring"&&cycles>55){
 File.WriteAllText(Path.Combine(dir,"test.txt"),"live meter="+(meter!=null)+" / "+Text("Heading")+" / "+Text("Answer")+" / hidden="+!IsWindowVisible(main));Click("Toggle");step++;}
 else if(step==2&&IsWindowEnabled(items["Toggle"])){File.AppendAllText(Path.Combine(dir,"test.txt")," / "+Text("Toggle")+" replay="+IsWindowEnabled(items["Replay"]));Quit();}
 }; }
 if(args.Length>0 && args[0]=="--check"){
 w.Loaded+=delegate{
 Update(); UI<Button>("Expand").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
 w.UpdateLayout();
 var img=new System.Windows.Media.Imaging.RenderTargetBitmap((int)w.ActualWidth,(int)w.ActualHeight,96,96,PixelFormats.Pbgra32);
 img.Render(w);var png=new System.Windows.Media.Imaging.PngBitmapEncoder();png.Frames.Add(System.Windows.Media.Imaging.BitmapFrame.Create(img));using(var file=File.Create(Path.Combine(dir,"preview.png")))png.Save(file);
 File.WriteAllText(Path.Combine(dir,"check.txt"),Text("Toggle")+" / "+Text("Replay")+" / "+Text("Ask")+" / "+Text("Voice")+" / "+Text("Auto")+" / "+Text("Answer")+" / "+w.ActualWidth+" / "+w.ActualHeight+" engine visible="+IsWindowVisible(main));
 w.Dispatcher.BeginInvoke(new Action(Quit));};}
 new Application().Run(w);
 }catch(Exception e){File.WriteAllText(Path.Combine(dir,"startup-error.txt"),e.ToString());}
 finally{if(tray!=null)tray.Dispose();if(main!=H.Zero)PostMessage(main,16,0,H.Zero);}
}
}

