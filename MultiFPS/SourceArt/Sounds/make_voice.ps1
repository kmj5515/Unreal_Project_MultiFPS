# 요원 대사 임시 음성: voice_lines.json의 ko를 Windows 한국어 음성(Heami)으로 읽어 Wav/Voice/<id>.wav (48kHz 16bit 모노).
# 실행: powershell -File make_voice.ps1   (다음 단계: 에디터에서 build_voice.py)
# 진짜 녹음으로 바꿀 땐 같은 이름의 wav로 덮어쓰고 build_voice.py만 다시 돌린다.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Speech
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$data = Get-Content (Join-Path $here 'voice_lines.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$out = Join-Path $here 'Wav\Voice'
New-Item -ItemType Directory -Force $out | Out-Null

$synth = New-Object System.Speech.Synthesis.SpeechSynthesizer
$voice = $synth.GetInstalledVoices() | Where-Object { $_.VoiceInfo.Culture.Name -eq 'ko-KR' } | Select-Object -First 1
if (-not $voice) { throw 'ko-KR voice not installed' }
$synth.SelectVoice($voice.VoiceInfo.Name)
$format = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(48000, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen, [System.Speech.AudioFormat.AudioChannel]::Mono)

foreach ($agent in $data.agents.PSObject.Properties) {
    $style = $data.voices.($agent.Name)
    foreach ($ability in $agent.Value.PSObject.Properties) {
        foreach ($line in $ability.Value) {
            $file = Join-Path $out ($line.id + '.wav')
            $synth.SetOutputToWaveFile($file, $format)
            $synth.Rate = [int]$style.rate
            $text = [System.Security.SecurityElement]::Escape($line.ko)
            $ssml = "<speak version='1.0' xmlns='http://www.w3.org/2001/10/synthesis' xml:lang='ko-KR'><prosody pitch='$($style.pitch)'>$text</prosody></speak>"
            $synth.SpeakSsml($ssml)
            $synth.SetOutputToNull()
            Write-Output "$($line.id)"
        }
    }
}
$synth.Dispose()
