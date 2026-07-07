param(
  [string]$Port = "COM18",
  [int]$Baud = 115200,
  [string[]]$Command = @("AT", "AT+GMR")
)

$ErrorActionPreference = "Stop"

Write-Host "Opening $Port at $Baud baud..."
$serial = [System.IO.Ports.SerialPort]::new($Port, $Baud, [System.IO.Ports.Parity]::None, 8, [System.IO.Ports.StopBits]::One)
$serial.NewLine = "`r`n"
$serial.ReadTimeout = 1000
$serial.WriteTimeout = 1000

try {
  $serial.Open()
  Start-Sleep -Milliseconds 200

  foreach ($cmd in $Command) {
    Write-Host ">>> $cmd"
    $serial.Write("$cmd`r`n")
    $deadline = [DateTime]::UtcNow.AddMilliseconds(1800)

    while ([DateTime]::UtcNow -lt $deadline) {
      try {
        $line = $serial.ReadLine()
        if ($line.Length -gt 0) {
          Write-Host "<<< $line"
        }
      } catch [TimeoutException] {
        break
      }
    }
  }
} finally {
  if ($serial.IsOpen) {
    $serial.Close()
  }
}
