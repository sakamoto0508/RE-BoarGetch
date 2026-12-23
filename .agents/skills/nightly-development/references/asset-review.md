# アセットとプレイヤー体験

対象の行を併用し、仕様・コンセプト・同系統の既存 Asset と同条件で比較。証拠には版、視点・倍率、フレームや時刻、描画条件を添える。静止画だけで時間変化を判断しない。

|対象と一次資料|品質の観点|技術の観点|
|---|---|---|
|Blender Model、周回画像・ワイヤー・Import 情報|コンセプトとの一致、360度のシルエット、形状・色、背面と接合部、実寸感|Mesh の穴・重複、Normal、UV、Origin、Scale、Transform、Material 構成、Pivot、Collision、UE 取込適性|
|キャラクター・物体の Animation、側面と正面の連続画像・動画、カーブ|ポーズ、重心移動、Anticipation、Follow Through、Timing と Spacing、慣性|骨格の破綻、接地、Foot Sliding、既存動作との接続、ループ、Notify と Gameplay の同期|
|Niagara VFX、発生から消散までの映像と統計|発生条件と意味、視認性、発光・色・明暗差、形状と動きの時間変化、他演出との強弱、RetroRender 後の見え方|負荷・Overdraw、寿命、再発火、停止・中断・破棄後の残留|
|Material、適用先の比較画像・グラフ・統計|照明差、質感、継ぎ目、発光と輪郭、最終描画|親と Instance、パラメータ、UV、Blend、Shader Compile と負荷|
|Level、俯瞰・プレイヤー視点・配置情報|ランドマーク、視認性、導線、世界観、装飾量、既存ステージとの整合|Collision、NavMesh、到達性、開始位置・Spawn・進行への影響|
|UI、各解像度の画面・遷移記録|情報量、可読性、誘導、操作性、世界観、既存画面・機能との整合|720p／1080p、RetroRender 有無、アンカー、入力方式、Focus と復帰|
