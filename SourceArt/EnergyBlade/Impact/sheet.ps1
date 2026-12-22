$ErrorActionPreference="Stop"
Set-Location $PSScriptRoot
Add-Type -AssemblyName System.Drawing
$font=[Drawing.Font]::new("Consolas",11)
$sheet=[Drawing.Bitmap]::new(6*242,4*215+44)
$g=[Drawing.Graphics]::FromImage($sheet)
$g.Clear([Drawing.Color]::FromArgb(18,27,43))
$g.DrawString("EnergyBlade Hit    /    UE 5.8    /    Entry    /    512 x 384    /    HFOV 46    /    Simulation (ms)    /    v1",$font,[Drawing.Brushes]::White,10,10)
$labels="Hit","Retro","Success","SuccessRetro"
$times=20,40,80,120,160,240
$rows=foreach($file in Get-ChildItem FramesManual/*.png){
 $name,$stamp=$file.BaseName.Split("_")
 $b=[Drawing.Bitmap]::FromFile($file.FullName)
 $x=[Array]::IndexOf($times,[int]$stamp)
 $y=[Array]::IndexOf($labels,$name)
 if($x -ge 0 -and $y -ge 0){
    $g.DrawImage($b,$x*242+2,$y*215+44,238,179)
    $g.DrawString("$name   $stamp",$font,[Drawing.Brushes]::LightCyan,$x*242+6,$y*215+225)
 }
 $lock=$b.LockBits([Drawing.Rectangle]::new(0,0,$b.Width,$b.Height),[Drawing.Imaging.ImageLockMode]::ReadOnly,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
 $bytes=[byte[]]::new($lock.Stride*$b.Height)
 [Runtime.InteropServices.Marshal]::Copy($lock.Scan0,$bytes,0,$bytes.Length)
 $b.UnlockBits($lock)
 $b.Dispose()
 $n=0;$w=0
 for($i=0;$i -lt $bytes.Length;$i+=4){
    if($bytes[$i] -gt 32 -or $bytes[$i+1] -gt 32 -or $bytes[$i+2] -gt 32){$n++}
    if($bytes[$i] -gt 190 -and $bytes[$i+1] -gt 190 -and $bytes[$i+2] -gt 190){$w++}
 }
 [pscustomobject]@{view=$name;ms=[int]$stamp;lit=$n;white=$w}
}
$sheet.Save((Join-Path $PSScriptRoot 'Impact.png'),[Drawing.Imaging.ImageFormat]::Png)
$g.Dispose();$font.Dispose();$sheet.Dispose()
$rows | Export-Csv samples.csv -NoTypeInformation

