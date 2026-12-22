$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
Add-Type -AssemblyName System.Drawing
$report=Get-Content reload.json -Raw | ConvertFrom-Json
$ref=Get-Content roundtrip.json -Raw | ConvertFrom-Json
if($report.error){throw $report.error}
function Read-TrailRgb([string]$name){
 $bmp=[Drawing.Bitmap]::FromFile((Join-Path $PSScriptRoot ('FramesV2/'+$name)))
 $data=$bmp.LockBits([Drawing.Rectangle]::new(0,0,$bmp.Width,$bmp.Height),[Drawing.Imaging.ImageLockMode]::ReadOnly,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
 $arr=[byte[]]::new($data.Stride*$data.Height)
 [Runtime.InteropServices.Marshal]::Copy($data.Scan0,$arr,0,$arr.Length)
 $bmp.UnlockBits($data)
 $bmp.Dispose()
 return ,$arr
}
Add-Type -TypeDefinition @"
public static class TrailPixelCounters {
 public static int[] Count(byte[] a, byte[] b, byte[] solo){
  int diff=0,blue=0,retro=0,pre=0,post=0,peak=0,active=0;
  bool[] before=new bool[256],after=new bool[256];
  for(int i=0;i<a.Length;i+=4){
    if(a[i]!=b[i]||a[i+1]!=b[i+1]||a[i+2]!=b[i+2])diff++;
    if(a[i]>a[i+2]+15)blue++;
    if(b[i]>b[i+2]+15)retro++;
    if(!before[a[i]]){before[a[i]]=true;pre++;}
    if(!after[b[i]]){after[b[i]]=true;post++;}
    if(solo[i]>peak)peak=solo[i];
    if(solo[i]>8)active++;
  }
  return new int[]{diff,blue,retro,pre,post,peak,active};
 }
}
"@
$rows=foreach($k in 'Ground','Air'){
 $first=$report.assets.$k.params.FirstFrame
 $last=$report.assets.$k.params.LastFrame
 foreach($shot in ($report.frames | Where-Object file -Like "$($k)_Isolated_*")){
  $f=$shot.frame
  $solo=Read-TrailRgb $shot.file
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
  $diff,$blue,$blueRetro,$pre,$postCount,$peak,$active=[TrailPixelCounters]::Count($rear,$post,$solo)
  [pscustomobject]@{RGBChanged=$diff;BlueLevelsBefore=$pre;BlueLevelsAfter=$postCount;BluePixelsRear=$blue;BluePixelsRetro=$blueRetro;Motion=$k;Frame=$f;UESeconds=$pose.pos;HandErrorCm=$drift;BlueGT8Of196608=$active;MaxBlue=$peak;RetroDiffers=((Get-FileHash "FramesV2/$id").Hash -ne (Get-FileHash "FramesV2/$retro").Hash)}
 }
}
$rows | Export-Csv -NoTypeInformation 'samples_v2.csv'
$rows | Format-Table

