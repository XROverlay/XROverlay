param(
    [Parameter(Mandatory = $true)][string]$Title,
    [string]$Content = "",
    [string]$Source = "PowerShell",
    [double]$Timeout = 4,
    [int]$Port = 47830
)

$payload = [ordered]@{ title = $Title; content = $Content; source = $Source; timeout = $Timeout } | ConvertTo-Json -Compress
$bytes = [System.Text.Encoding]::UTF8.GetBytes($payload)
$client = [System.Net.Sockets.UdpClient]::new()
try {
    [void]$client.Send($bytes, $bytes.Length, "127.0.0.1", $Port)
    Write-Output "sent to udp://127.0.0.1:${Port}: $payload"
} finally {
    $client.Dispose()
}
