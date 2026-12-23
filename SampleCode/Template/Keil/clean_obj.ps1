param([switch]$Apply)

$ErrorActionPreference = 'Stop'
$root = Get-Item -LiteralPath (Join-Path $PSScriptRoot '../../..')
$keilPath = Join-Path $root.FullName 'SampleCode\Template\Keil'
if ($keilPath -ine [IO.Path]::GetFullPath($PSScriptRoot)) {
    throw 'Unexpected Keil project directory.'
}

$path = $root.FullName
foreach ($part in @('', 'SampleCode', 'Template', 'Keil')) {
    if ($part) { $path = Join-Path $path $part }
    $directory = Get-Item -LiteralPath $path -Force
    if (!$directory.PSIsContainer -or ($directory.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected project path: $path"
    }
}

$sources = @('clk', 'gpio', 'main', 'pdma', 'retarget', 'rgb_effect', 'rgb_led',
             'spi', 'startup_m031series', 'sys', 'system_m031series', 'timer', 'uart')
$outputs = @{
    obj = @('template.lnp', 'Template_Project.dep') + @($sources | ForEach-Object { "$_.o"; "$_.d" })
    lst = @($sources | ForEach-Object { "$_.i"; "$_.lst" })
}

$files = foreach ($name in @('obj', 'lst')) {
    $directoryPath = Join-Path $keilPath $name
    if (!(Test-Path -LiteralPath $directoryPath)) { continue }
    $directory = Get-Item -LiteralPath $directoryPath -Force
    if (!$directory.PSIsContainer -or ($directory.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected output directory: $directoryPath"
    }
    foreach ($fileName in $outputs[$name]) {
        $filePath = Join-Path $directoryPath $fileName
        if (!(Test-Path -LiteralPath $filePath)) { continue }
        $file = Get-Item -LiteralPath $filePath -Force
        if ($file.PSIsContainer -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Unexpected compiler output: $filePath"
        }
        $file
    }
}

foreach ($file in $files) {
    if ($Apply) { Remove-Item -LiteralPath $file.FullName }
    $file.FullName
}
