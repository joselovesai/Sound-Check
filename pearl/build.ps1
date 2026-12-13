$fx="C:\Windows\Microsoft.NET\Framework64\v4.0.30319"
& "$fx\csc.exe" /nologo /target:winexe /platform:x64 /win32icon:src\SoundCheck.ico /out:build\Pearl\SoundCheck.exe /resource:pearl\Panel.xaml,Panel.xaml /r:System.Xaml.dll /r:System.Windows.Forms.dll /r:System.Drawing.dll "/r:$fx\WPF\WindowsBase.dll" "/r:$fx\WPF\PresentationCore.dll" "/r:$fx\WPF\PresentationFramework.dll" pearl\Glass.cs

