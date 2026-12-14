# The LaunchPad XDS110 and the PCB FT230XS both appear as serial ports.
# Run .\usb.ps1 to list ports, then .\usb.ps1 -Port COM5 -Command PING
param(
    [ValidatePattern('^COM[1-9][0-9]*$')][string]$Port,
    [ValidateSet('PING','ECHO','HDC','INA','I2C','SPI')][string]$Command = 'PING',
    [ValidatePattern('^[\x20-\x7E]{1,58}\z')][string]$Message = 'Hello World'
)

$ErrorActionPreference = 'Stop'
if (!$Port) {
    [System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object
    return
}

$Command = $Command.ToUpperInvariant()
$request = if ($Command -eq 'ECHO') { "ECHO $Message" } else { $Command }
$serial = [System.IO.Ports.SerialPort]::new($Port, 115200, 'None', 8, 'One')
try {
    $serial.ReadTimeout = 2000
    $serial.WriteTimeout = 1000
    $serial.Open()
    $serial.DiscardInBuffer()
    $serial.WriteLine($request)
    $reply = $serial.ReadLine().TrimEnd([char]13)

    # A successful transfer still has to return the expected reply.
    $ok = switch ($Command) {
        'PING' { $reply -ceq 'PONG' }
        'ECHO' { $reply -ceq $Message }
        'HDC'  { $reply -ceq 'HDC2080 OK' }
        'INA'  { $reply -ceq 'INA226 OK' }
        'I2C'  { $reply -ceq 'HDC2080 OK | INA226 OK' }
        'SPI'  { $reply -cmatch '^SPI OK (C22814|684017)$' }
    }
    if (!$ok) { throw "Unexpected reply to $Command on $Port - $reply" }
    $reply
} catch [TimeoutException] {
    throw "Serial timeout on $Port. Check power, firmware and the selected port."
} finally {
    $serial.Dispose()
}
