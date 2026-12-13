param([string]$Destination = "$PSScriptRoot\..\build\speech")
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Speech
$folder = New-Item -Force -ItemType Directory -Path $Destination
$voice = New-Object System.Speech.Synthesis.SpeechSynthesizer
$format = [System.Speech.AudioFormat.SpeechAudioFormatInfo]::new(16000, 'Sixteen', 'Mono')
try {
    $voice.SelectVoiceByHints('Female', 'Adult', 0, [cultureinfo]'en-US')
    foreach ($item in (Import-Csv "$PSScriptRoot\cases.csv")) {
        $voice.SetOutputToWaveFile((Join-Path $folder.FullName "$($item.id).wav"), $format)
        $voice.Speak($item.text)
        $voice.SetOutputToNull()
    }
    $voice.Voice.Name
} finally {
    $voice.Dispose()
}
