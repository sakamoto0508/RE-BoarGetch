$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
Add-Type -AssemblyName System.Drawing
$font=[Drawing.Font]::new('Consolas',13,[Drawing.FontStyle]::Bold)
$small=[Drawing.Font]::new('Consolas',10)
foreach($motion in 'Ground','Air'){
 $ids=if($motion -eq 'Ground'){9,11,12,13,14,15,17,19,22}else{8,11,13,14,15,16,17,18,24}
 $views='Isolated','Rear','Retro','Side'
 $canvas=[Drawing.Bitmap]::new(9*230,4*203+40)
 $g=[Drawing.Graphics]::FromImage($canvas)
 $g.Clear([Drawing.Color]::FromArgb(17,27,43))
 $g.DrawString("RE-BoarGetch   /   EnergyBlade   /   $motion   /   v2     ·     UE 5.8   Entry   ·   50 fps   ·   SceneCapture 512 x 384   ·   No PIE",$font,[Drawing.Brushes]::White,7,9)
 for($i=0;$i -lt 4;$i++){
  for($j=0;$j -lt 9;$j++){
   $frame=$ids[$j]
   $path=Join-Path $PSScriptRoot ('FramesV2/{0}_{1}_{2:00}.png' -f $motion,$views[$i],$frame)
   $pic=[Drawing.Bitmap]::FromFile($path)
   $x=$j*230+2;$y=$i*203+40
   $g.DrawImage($pic,$x,$y,226,170)
   $g.DrawString(('{0}   F{1:00}   {2}ms' -f $views[$i],$frame,($frame*20)),$small,[Drawing.Brushes]::LightCyan,$x+4,$y+175)
   $pic.Dispose()
  }
 }
 $canvas.Save((Join-Path $PSScriptRoot "$motion.png"),[Drawing.Imaging.ImageFormat]::Png)
 $g.Dispose();$canvas.Dispose()
}
$font.Dispose();$small.Dispose()
