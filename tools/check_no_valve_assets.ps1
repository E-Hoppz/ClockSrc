param([string]$Root=(Split-Path $PSScriptRoot -Parent))
$bad=@('.bsp','.mdl','.spr','.wad','.pak','.wav','.mp3','.tga','.bmp','.nod','.cdi')
$hits=@(Get-ChildItem -LiteralPath $Root -Recurse -File | Where-Object { $bad -contains $_.Extension.ToLower() })
Write-Output "checked $Root hits=$($hits.Count)"
$hits | ForEach-Object FullName
if($hits.Count){ exit 1 } else { exit 0 }
