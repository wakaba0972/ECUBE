@echo off
chcp 65001 > nul

powershell -NoProfile -Command "$releases = Invoke-RestMethod 'https://api.github.com/repos/wakaba0972/ECUBE/releases?per_page=5'; [array]::Reverse($releases); $releases | ForEach-Object { $tag = $_.tag_name; $_.assets | Select-Object @{N='Version';E={$tag}}, name, download_count } | Format-Table -AutoSize"

pause