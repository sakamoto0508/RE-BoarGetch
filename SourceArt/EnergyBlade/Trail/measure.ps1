$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
Add-Type -AssemblyName System.Drawing
$report=Get-Content reload.json -Raw | ConvertFrom-Json
$ref=Get-Content roundtrip.json -Raw | ConvertFrom-Json
if($report.error){throw $report.error}
function Read-TrailRgb([string]$name){
 $bmp=[Drawing.Bitmap]::FromFile((Join-Path $PSScriptRoot ('Frames/'+$name)))
 $data=$bmp.LockBits([Drawing.Rectangle]::new(0,0,$bmp.Width,$bmp.Height),[Drawing.Imaging.ImageLockMode]::ReadOnly,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
 $arr=[byte[]]::new($data.Stride*$data.Height)
 [Runtime.InteropServices.Marshal]::Copy($data.Scan0,$arr,0,$arr.Length)
 $bmp.UnlockBits($data)
 $bmp.Dispose()
 return ,$arr
}
$rows=foreach($k in 'Ground','Air'){
 $first=$report.assets.$k.params.FirstFrame
 $last=$report.assets.$k.params.LastFrame
 foreach($shot in ($report.frames | Where-Object file -Like "$($k)_Isolated_*")){
  $f=$shot.frame
  $image=[Drawing.Bitmap]::FromFile((Join-Path $PSScriptRoot ('Frames/'+$shot.file)))
  $active=0; $peak=0
  for($x=0;$x -lt 512;$x+=2){
   for($y=0;$y -lt 384;$y+=2){
    $pixel=$image.GetPixel($x,$y)
    if($pixel.B -gt 8){$active++}
    if($pixel.B -gt $peak){$peak=$pixel.B}
   }
  }
  $image.Dispose()
  $id='{0}_Rear_{1:00}.png' -f $k,$f
  $retro='{0}_Retro_{1:00}.png' -f $k,$f
  $pose=$report.frames | Where-Object file -EQ $id
  $drift=$null
  if($f -ge $first -and $f -le $last){
   $v=($ref.$k.frames | Where-Object frame -EQ $f).hand_cm
   if($pose.hand -notmatch 'x: ([-.0-9]+), y: ([-.0-9]+), z: ([-.0-9]+)'){throw $pose.hand}
   $drift=[math]::Round([math]::Sqrt([math]::Pow([double]$Matches[1]-$v[0],2)+[math]::Pow([double]$Matches[2]-$v[1],2)+[math]::Pow([double]$Matches[3]-$v[2],2)),3)
  }
  $rear=Read-TrailRgb $id
  $post=Read-TrailRgb $retro
  $diff=0;$unique=[System.Collections.Generic.HashSet[byte]]::new()
  $before=[System.Collections.Generic.HashSet[byte]]::new()
  $blue=0;$blueRetro=0
  for($p=0;$p -lt $rear.Length;$p+=4){
    if($rear[$p] -ne $post[$p] -or $rear[$p+1] -ne $post[$p+1] -or $rear[$p+2] -ne $post[$p+2]){$diff++}
    if($rear[$p] -gt $rear[$p+2]+15){$blue++}
    if($post[$p] -gt $post[$p+2]+15){$blueRetro++}
    [void]$unique.Add($post[$p]);[void]$before.Add($rear[$p])
  }
  [pscustomobject]@{RGBChanged=$diff;BlueLevelsBefore=$before.Count;BlueLevelsAfter=$unique.Count;BluePixelsRear=$blue;BluePixelsRetro=$blueRetro;Motion=$k;Frame=$f;UESeconds=$pose.pos;HandErrorCm=$drift;BlueGT8SamplesOf49152=$active;MaxBlue=$peak;RetroDiffers=((Get-FileHash "Frames/$id").Hash -ne (Get-FileHash "Frames/$retro").Hash)}
 }
}
$rows | Export-Csv -NoTypeInformation 'samples.csv'
$rows | Format-Table

