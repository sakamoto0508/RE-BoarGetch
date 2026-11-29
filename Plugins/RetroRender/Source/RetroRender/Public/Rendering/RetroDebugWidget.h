#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RetroDebugWidget.generated.h"
class ARetroCompareActor;
class URetroRenderComponent;
class UTextBlock;
class USlider;

/** 画面左下に今のプリセット名と開閉キーを出す、検証用の小さな表示。 */
UCLASS()
class RETRORENDER_API URetroStatusWidget : public UUserWidget
{
 GENERATED_BODY()
public:
 void Refresh(URetroRenderComponent* Renderer);
protected:
 virtual TSharedRef<SWidget> RebuildWidget() override;
private:
 /** プリセット名を出す文字。 */
 UPROPERTY(Transient) TObjectPtr<UTextBlock> Label;
};

/** デバッグUIの1行。パラメータ1つの名前・値とスライダーを持ち、動かした値をComponentへ渡す。 */
UCLASS()
class RETRORENDER_API URetroParameterRow : public UUserWidget
{
 GENERATED_BODY()
public:
 /** 操作するComponentと、GetRetroParameterDescriptors()の何番目のパラメータかを決める。Widgetを組み立てる前に呼ぶ。 */
 void Configure(URetroRenderComponent* InRenderer, int32 Index);
 void Refresh();
protected:
 virtual TSharedRef<SWidget> RebuildWidget() override;
 virtual void NativeConstruct() override;
private:
 UFUNCTION() void Changed(float Value);
 /** 値を読み書きする描画Component。 */
 UPROPERTY(Transient) TObjectPtr<URetroRenderComponent> Renderer;
 /** 値を変えるスライダー。範囲はパラメータの記述子に従う。 */
 UPROPERTY(Transient) TObjectPtr<USlider> Slider;
 /** パラメータ名と今の値を出す文字。 */
 UPROPERTY(Transient) TObjectPtr<UTextBlock> Label;
 /** GetRetroParameterDescriptors()の中での位置。 */
 int32 ParameterIndex=0;
};

/** プリセットの切り替え・CRTの重ね掛け・撮影・全パラメータのスライダーを並べた検証用パネル。 */
UCLASS()
class RETRORENDER_API URetroDebugWidget : public UUserWidget
{
 GENERATED_BODY()
public:
 /** 操作対象の検証用Actor。Widgetを組み立てる前に呼ぶ。 */
 void Configure(ARetroCompareActor* InOwner) { Harness=InOwner; }
 void Refresh();
protected:
 virtual TSharedRef<SWidget> RebuildWidget() override;
 virtual void NativeConstruct() override;
 virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Event) override;
private:
 void Select(uint8 Index);
 UFUNCTION() void Off();
 UFUNCTION() void PS1();
 UFUNCTION() void N64();
 UFUNCTION() void PS2();
 UFUNCTION() void CRT();
 UFUNCTION() void ToggleCRT();
 UFUNCTION() void Reset();
 UFUNCTION() void Capture();
 UFUNCTION() void Compare();
 UFUNCTION() void Close();
 /** このパネルを開いた検証用Actor。プリセットの変更と撮影はこのActorを通す。 */
 UPROPERTY(Transient) TObjectPtr<ARetroCompareActor> Harness;
 /** プリセット名・開閉キー・Materialの読み込み状態を出す見出し。 */
 UPROPERTY(Transient) TObjectPtr<UTextBlock> Title;
 /** パラメータごとの行。プリセットを変えたら値を読み直す。 */
 UPROPERTY(Transient) TArray<TObjectPtr<URetroParameterRow>> Rows;
};
