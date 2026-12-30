#include "DataSync/BoarUITextAsset.h"

#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Widget.h"
#include "DataSync/BoarTuningCsv.h"
#include "DataSync/BoarUITextValidation.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "InputAction.h"
#include "Internationalization/TextPackageNamespaceUtil.h"
#include "Misc/PackageName.h"
#include "UI/Menu/BoarControlsWidget.h"
#include "UObject/EnumProperty.h"
#include "UObject/Package.h"
#include "UObject/TextProperty.h"
#include "UObject/UnrealType.h"
#include "UObject/UObjectHash.h"
#include "WidgetBlueprint.h"

namespace
{
	const TCHAR* const SyncedAssetPaths[] = {
		TEXT("/Game/REBoarGetch/Levels/Tutorial/DA_TutorialCatalog"),
		TEXT("/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config"),
		TEXT("/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage02StageConfig"),
		TEXT("/Game/REBoarGetch/DataAssets/Gadget/DA_Gadget"),
		TEXT("/Game/REBoarGetch/DataAssets/Gadget/DA_Gadget_BoarRadar"),
	};

	/** Class Defaultsに画面の文章を持つ、WBP以外のBlueprint。WBPは一覧を作らず、フォルダーから探す。 */
	const TCHAR* const SyncedBlueprintPaths[] = {
		TEXT("/Game/REBoarGetch/BP/Lobby/BP_GM_GadgetTest_Radar"),
		TEXT("/Game/REBoarGetch/BP/Lobby/BP_StageEntrance_Stage01_Redesign"),
	};

	const TCHAR* const ExcludedAssetPaths[] = {
		TEXT("/Game/REBoarGetch/DataAssets/StageConfig/DA_TestStageConfig"),
		TEXT("/Game/REBoarGetch/Levels/Tutorial/Dev/DA_TutorialCatalog_DevCheck"),
	};

	/** 同期する1項目（FTextの変数）。 */
	struct FTextField
	{
		/** 変数名。Keyの末尾にも使う。 */
		const TCHAR* Name;

		/** 表示側がFText::Formatへ渡す項目か。 */
		bool bIsFormat;
	};

	/** 同じIDで区別する文章の種類。 */
	struct FTextKind
	{
		/** Keyの先頭に使う種類の名前。 */
		const TCHAR* Name;

		/** DataAssetのクラス。UGadgetDataAssetは他モジュールへ公開されていないため、名前で探す。 */
		const TCHAR* ClassPath;

		/** 文章を持つ構造体の配列。DataAsset自身が文章を持つならnullptr。 */
		const TCHAR* ArrayName;

		/** IDの変数。 */
		const TCHAR* IdName;

		/** 同期する項目。CSVの行もこの順に並ぶ。 */
		TArray<FTextField> Fields;
	};

	const TArray<FTextKind>& GetKinds()
	{
		static const TArray<FTextKind> Kinds = {
			{TEXT("Tutorial"), TEXT("/Script/REBoarGetch.BoarTutorialCatalog"), TEXT("Definitions"), TEXT("TutorialId"), {{TEXT("Header"), false}, {TEXT("Message"), true}}},
			{TEXT("Objective"), TEXT("/Script/REBoarGetch.BoarTutorialCatalog"), TEXT("ObjectiveGuides"), TEXT("Objective"), {{TEXT("Title"), false}, {TEXT("Hint"), true}}},
			{TEXT("Stage"), TEXT("/Script/REBoarGetch.StageConfig"), nullptr, TEXT("StageId"), {{TEXT("DisplayName"), false}, {TEXT("Description"), false}}},
			{TEXT("Boar"), TEXT("/Script/REBoarGetch.StageConfig"), TEXT("BoarSpawnDefinitions"), TEXT("BoarUniqueId"),
				{{TEXT("EncyclopediaName"), false}, {TEXT("EncyclopediaDescription"), false}, {TEXT("EncyclopediaTraits"), false}}},
			{TEXT("Gadget"), TEXT("/Script/REBoarGetch.GadgetDataAsset"), nullptr, TEXT("GadgetId"),
				{{TEXT("DisplayName"), false}, {TEXT("RoleText"), false}, {TEXT("Description"), false}, {TEXT("TeaserText"), false}}},
		};
		return Kinds;
	}

	/** 実行時にC++が必ず別の文章へ差し替える、WBPの部品。直しても画面に出ないため、CSVに含めない。 */
	struct FRuntimeTexts
	{
		/** WBPの名前。 */
		const TCHAR* Blueprint;

		/** 部品の名前。空なら、そのWBPの全部品。 */
		TArray<FName> Widgets;
	};

	const TArray<FRuntimeTexts>& GetRuntimeTexts()
	{
		static const TArray<FRuntimeTexts> Texts = {
			{TEXT("WBP_ArchiveBoarCard_CRT"), {}},
			{TEXT("WBP_ArchiveDisplaySelection_CRT"), {TEXT("DetailText"), TEXT("Status")}},
			{TEXT("WBP_BoarEncyclopedia_CRT"), {TEXT("Text_Progress"), TEXT("Text_PhotoStatus"), TEXT("Text_TypeProgress"), TEXT("Text_Details")}},
			{TEXT("WBP_CRTListEntry"), {}},
			{TEXT("WBP_GadgetLoadout_CRT"), {TEXT("Heading"), TEXT("Guide"), TEXT("CandidatesCaption"), TEXT("Text_InfoTitle"), TEXT("Text_InfoBody"), TEXT("Text_Status"), TEXT("Text_TabPrevKey"),
				TEXT("Text_TabNextKey"), TEXT("Text_PortraitBadge"), TEXT("Text_DetailName"), TEXT("Text_DetailRole"), TEXT("Text_DetailDescription"), TEXT("Text_DetailState")}},
			{TEXT("WBP_GadgetUnlockReveal_CRT"), {TEXT("Text_Heading"), TEXT("Text_SubHeading"), TEXT("Text_GadgetName"), TEXT("Text_GadgetRole"),
				TEXT("Text_GadgetDescription"), TEXT("Text_UnlockNote"), TEXT("Text_Guide")}},
			{TEXT("WBP_PlayerHUD_CRT"), {TEXT("CurrentCaptureCount"), TEXT("TargetCaptureCount"), TEXT("CurrentHP"), TEXT("MaxHP")}},
			{TEXT("WBP_DestinationMarker_CRT"), {}},
			{TEXT("WBP_LobbyStageSelect_CRT"), {TEXT("Text_StageNumber"), TEXT("StageName"), TEXT("StageDescription"), TEXT("Text_StageStatus"), TEXT("TargetCount"), TEXT("CoinProgressValue"), TEXT("BookProgressValue")}},
			{TEXT("WBP_StageSelectEntry"), {}},
			{TEXT("WBP_ControlsRow"), {}},
			{TEXT("WBP_Controls_CRT"), {TEXT("BackKeyText")}},
			{TEXT("WBP_Settings_CRT"), {TEXT("Text_BGMValue"), TEXT("Text_SEValue")}},
			{TEXT("WBP_TitleOptions"), {TEXT("Text_BGMValue"), TEXT("Text_SEValue")}},
			{TEXT("WBP_ResultBoarCard_CRT"), {}},
			{TEXT("WBP_Result_CRT"), {TEXT("StageNameText"), TEXT("NewBoarEmptyText"), TEXT("Text_SaveWarning"), TEXT("Text_CapturedCount"), TEXT("Text_TargetCount"), TEXT("ClearTimeValue"),
				TEXT("SpecialCoinCountValue"), TEXT("NewBoarCountValue")}},
			{TEXT("WBP_StageIntroductionTitle"), {}},
			{TEXT("WBP_Tutorial_CRT"), {TEXT("GuideKeyText"), TEXT("GuideMessageText"), TEXT("GuideConfirmKeyText"), TEXT("GuideConfirmText"), TEXT("CommunicationHeaderText"), TEXT("CommunicationMessageText"),
				TEXT("CommunicationKeyText"), TEXT("CommunicationConfirmKeyText"), TEXT("CommunicationConfirmText"), TEXT("FocusMessageText")}},
			{TEXT("WBP_FacilitySign"), {}},
		};
		return Texts;
	}

	bool IsRuntimeText(const FString& Blueprint, const FName Widget)
	{
		const FRuntimeTexts* Texts = GetRuntimeTexts().FindByPredicate([&Blueprint](const FRuntimeTexts& Entry) { return Blueprint == Entry.Blueprint; });
		return Texts && (Texts->Widgets.IsEmpty() || Texts->Widgets.Contains(Widget));
	}

	/** 1つのIDに属する文章のまとまり。 */
	struct FTextEntry
	{
		/** ID。空や無効ならば空文字列。 */
		FString Id;

		/** 並べ替えに使う番号。enumのIDは定義順、それ以外は0。 */
		int64 Order = 0;

		/** 文章を持つ構造体またはDataAssetの先頭。 */
		void* Container = nullptr;
	};

	/** 走査で見つけた1つのFText。 */
	struct FTextSlot
	{
		/** 「種類/ID/項目名」。 */
		FString Key;

		/** 参考列に出す場所。 */
		FString Location;

		/** 書式として使われる項目か。 */
		bool bIsFormat = false;

		/** 同期するFText。 */
		FText* Text = nullptr;

		/** Textを持つオブジェクト。Undoに記録する対象。 */
		UObject* Owner = nullptr;

		/** Designerの部品だけが持つ、コンパイル済みの写し。同じ文章にそろえると、コンパイルし直さなくても次のPIEに反映される。 */
		FText* CompiledText = nullptr;

		/** CompiledTextを持つオブジェクト。 */
		UObject* CompiledOwner = nullptr;

		/** 文章を空にしたときも、使えるプレースホルダーが分かるように参照するC++の既定値。なければnullptr。 */
		const FText* NativeText = nullptr;
	};

	FTextEntry MakeEntry(const UStruct& Struct, const FTextKind& Kind, void* Container, FBoarTuningReport& Report)
	{
		FTextEntry Entry;
		Entry.Container = Container;
		const FProperty* Property = FindFProperty<FProperty>(&Struct, Kind.IdName);

		if (const FNameProperty* Name = CastField<FNameProperty>(Property))
		{
			const FName Id = Name->GetPropertyValue_InContainer(Container);
			Entry.Id = Id.IsNone() ? FString() : Id.ToString();
		}
		else if (const FEnumProperty* Enum = CastField<FEnumProperty>(Property))
		{
			Entry.Order = Enum->GetUnderlyingProperty()->GetSignedIntPropertyValue(Enum->ContainerPtrToValuePtr<void>(Container));
			const FString ValueName = Enum->GetEnum()->GetNameStringByValue(Entry.Order);
			Entry.Id = ValueName == TEXT("None") ? FString() : ValueName;
		}
		else
		{
			Report.Error(FString::Printf(TEXT("%s に、IDの変数「%s」がないか、型が変わっています。同期コードの修正が必要です。"), *Struct.GetName(), Kind.IdName));
		}

		return Entry;
	}

	FString GetSource(const FText& Text)
	{
		const FString* Source = FTextInspector::GetSourceString(Text);
		return Source ? *Source : FString();
	}

	// C++の画面が持つ、Editorで編集できる文章だけを対象にする。エンジンのToolTipなどは画面の文章ではない。
	bool IsScreenProperty(const FProperty& Property)
	{
		const FString Package = Property.GetOwnerClass()->GetPackage()->GetName();
		return Property.HasAnyPropertyFlags(CPF_Edit) && !Property.HasAnyPropertyFlags(CPF_Transient) && (Package == TEXT("/Script/REBoarGetch") || !Package.StartsWith(TEXT("/Script/")));
	}

	void CollectClassDefaults(UBlueprint& Blueprint, TArray<FTextSlot>& Slots, FBoarTuningReport& Report)
	{
		UObject* Defaults = Blueprint.GeneratedClass->GetDefaultObject();
		const UClass* NativeClass = Blueprint.GeneratedClass;

		while (NativeClass && !NativeClass->HasAnyClassFlags(CLASS_Native))
			NativeClass = NativeClass->GetSuperClass();

		const UObject* NativeDefaults = NativeClass ? NativeClass->GetDefaultObject() : nullptr;
		const FString Id = Blueprint.GetName();
		auto Add = [&](const FString& Name, FText* Text, const FText* NativeText, const FString& Group = FString())
		{
			FTextSlot& Slot = Slots.AddDefaulted_GetRef();
			Slot.Key = FString::Printf(TEXT("Screen/%s/%s"), *Id, *Name);
			Slot.Location = FString::Printf(TEXT("%s > Class Defaults > %s%s"), *Id, *Group, *Name);
			Slot.Text = Text;
			Slot.Owner = Defaults;
			Slot.NativeText = NativeText;

			// どの項目を書式として使うかはC++側にしかないが、置き換わる目印があるものは必ず書式として使われる。
			Slot.bIsFormat = !BoarUITextValidation::DescribePlaceholders(GetSource(Text->IsEmpty() && NativeText ? *NativeText : *Text), false).IsEmpty();
		};

		for (TFieldIterator<FProperty> Property(Defaults->GetClass()); Property; ++Property)
		{
			if (!IsScreenProperty(**Property))
				continue;

			// Blueprintで追加した変数は、C++の既定値を持たない。
			const bool bHasNative = NativeDefaults && NativeClass->IsChildOf(Property->GetOwnerClass());

			if (const FTextProperty* Text = CastField<FTextProperty>(*Property))
			{
				Add(Text->GetName(), Text->GetPropertyValuePtr_InContainer(Defaults), bHasNative ? Text->GetPropertyValuePtr_InContainer(NativeDefaults) : nullptr);
			}
			else if (const FStructProperty* Struct = CastField<FStructProperty>(*Property))
			{
				// 画面の文章を1つの構造体にまとめているWBPがある。
				for (TFieldIterator<FTextProperty> Inner(Struct->Struct); Inner; ++Inner)
				{
					Add(Inner->GetName(), Inner->ContainerPtrToValuePtr<FText>(Struct->ContainerPtrToValuePtr<void>(Defaults)),
						bHasNative ? Inner->ContainerPtrToValuePtr<FText>(Struct->ContainerPtrToValuePtr<void>(NativeDefaults)) : nullptr, Struct->GetName() + TEXT(" > "));
				}
			}
		}

		const FArrayProperty* Entries = Defaults->IsA<UBoarControlsWidget>() ? FindFProperty<FArrayProperty>(Defaults->GetClass(), TEXT("Entries")) : nullptr;

		if (!Entries)
			return;

		// 操作一覧の項目には専用のIDがないため、並べ替えても変わらない最初のInput Actionの名前で区別する。
		FScriptArrayHelper_InContainer Helper(Entries, Defaults);

		for (int32 Index = 0; Index < Helper.Num(); ++Index)
		{
			FBoarControlsEntry& Entry = *reinterpret_cast<FBoarControlsEntry*>(Helper.GetRawPtr(Index));
			const UInputAction* Action = Entry.Actions.IsEmpty() ? nullptr : Entry.Actions[0].Get();

			if (!Action)
			{
				Report.Error(FString::Printf(TEXT("%s：Entries の%d番目（0から数える）にInput Actionがありません。Class Defaultsで設定してください。"), *Id, Index));
				continue;
			}

			Add(FString::Printf(TEXT("Entries.%s.Label"), *Action->GetName()), &Entry.Label, nullptr);
			Add(FString::Printf(TEXT("Entries.%s.Note"), *Action->GetName()), &Entry.Note, nullptr);
		}
	}

	void CollectLayout(UWidgetBlueprint& Blueprint, TArray<FTextSlot>& Slots, FBoarTuningReport& Report)
	{
		const FString Id = Blueprint.GetName();
		const UWidgetBlueprintGeneratedClass* Class = Cast<UWidgetBlueprintGeneratedClass>(Blueprint.GeneratedClass);
		UWidgetTree* CompiledTree = Class ? Class->GetWidgetTreeArchetype() : nullptr;
		TArray<UWidget*> Widgets = Blueprint.GetAllSourceWidgets();
		Widgets.Sort([](const UWidget& A, const UWidget& B) { return A.GetName() < B.GetName(); });

		// 部品の名前が変わると、差し替えられる仮の文章がCSVに現れてしまう。
		for (const FRuntimeTexts& Texts : GetRuntimeTexts())
		{
			for (const FName Name : Texts.Widgets)
			{
				if (Id == Texts.Blueprint && !Widgets.ContainsByPredicate([Name](const UWidget* Widget) { return Widget->GetFName() == Name; }))
					Report.Warning(FString::Printf(TEXT("%s に部品「%s」がありません。名前を変えた場合は、同期コードのGetRuntimeTextsも直してください。"), *Id, *Name.ToString()));
			}
		}

		for (UWidget* Widget : Widgets)
		{
			// TextBlockと、同じ「Text」を持つ独自の文字部品。
			const FTextProperty* Property = FindFProperty<FTextProperty>(Widget->GetClass(), TEXT("Text"));

			if (!Property || !Property->HasAnyPropertyFlags(CPF_Edit) || IsRuntimeText(Id, Widget->GetFName()))
				continue;

			FTextSlot& Slot = Slots.AddDefaulted_GetRef();
			Slot.Key = FString::Printf(TEXT("Layout/%s/%s"), *Id, *Widget->GetName());
			Slot.Location = FString::Printf(TEXT("%s > Designer > %s"), *Id, *Widget->GetName());
			Slot.Text = Property->GetPropertyValuePtr_InContainer(Widget);
			Slot.Owner = Widget;
			UWidget* Compiled = CompiledTree ? FindObject<UWidget>(CompiledTree, *Widget->GetName()) : nullptr;

			if (Compiled && Compiled->GetClass() == Widget->GetClass())
			{
				Slot.CompiledText = Property->GetPropertyValuePtr_InContainer(Compiled);
				Slot.CompiledOwner = Compiled;
			}
		}
	}

	TArray<FTextSlot> CollectSlots(UObject& Asset, FBoarTuningReport& Report)
	{
		TArray<FTextSlot> Slots;

		if (UBlueprint* Blueprint = Cast<UBlueprint>(&Asset))
		{
			if (!Blueprint->GeneratedClass)
			{
				Report.Error(FString::Printf(TEXT("%s のClass Defaultsを取得できません。開いてCompileしてください。"), *Blueprint->GetName()));
				return Slots;
			}

			CollectClassDefaults(*Blueprint, Slots, Report);

			if (UWidgetBlueprint* WidgetBlueprint = Cast<UWidgetBlueprint>(Blueprint))
				CollectLayout(*WidgetBlueprint, Slots, Report);

			return Slots;
		}

		for (const FTextKind& Kind : GetKinds())
		{
			if (!Asset.GetClass()->IsChildOf(FindObject<UClass>(nullptr, Kind.ClassPath)))
				continue;

			const UStruct* Struct = Asset.GetClass();
			TArray<FTextEntry> Entries;

			if (Kind.ArrayName)
			{
				const FArrayProperty* Array = FindFProperty<FArrayProperty>(Asset.GetClass(), Kind.ArrayName);
				const FStructProperty* Inner = Array ? CastField<FStructProperty>(Array->Inner) : nullptr;

				if (!Inner)
				{
					Report.Error(FString::Printf(TEXT("%s に、配列「%s」がないか、型が変わっています。同期コードの修正が必要です。"), *Asset.GetClass()->GetName(), Kind.ArrayName));
					continue;
				}

				Struct = Inner->Struct;
				FScriptArrayHelper_InContainer Helper(Array, &Asset);

				for (int32 Index = 0; Index < Helper.Num(); ++Index)
				{
					Entries.Add(MakeEntry(*Struct, Kind, Helper.GetRawPtr(Index), Report));

					if (Entries.Last().Id.IsEmpty())
						Report.Error(FString::Printf(TEXT("%s：%s の%d番目（0から数える）の「%s」が空です。DataAssetで設定してください。"), *Asset.GetName(), Kind.ArrayName, Index, Kind.IdName));
				}

				// DataAsset内の並べ替えでCSVに差分が出ないよう、IDの順に並べる。
				Entries.StableSort([](const FTextEntry& A, const FTextEntry& B) { return A.Order != B.Order ? A.Order < B.Order : A.Id < B.Id; });
			}
			else
			{
				Entries.Add(MakeEntry(*Struct, Kind, &Asset, Report));

				if (Entries.Last().Id.IsEmpty())
					Report.Error(FString::Printf(TEXT("%s：「%s」が空です。DataAssetで設定してください。"), *Asset.GetName(), Kind.IdName));
			}

			for (const FTextField& Field : Kind.Fields)
			{
				if (!FindFProperty<FTextProperty>(Struct, Field.Name))
					Report.Error(FString::Printf(TEXT("%s に、文章の変数「%s」がないか、型が変わっています。同期コードの修正が必要です。"), *Struct->GetName(), Field.Name));
			}

			for (const FTextEntry& Entry : Entries)
			{
				if (Entry.Id.IsEmpty())
					continue;

				for (const FTextField& Field : Kind.Fields)
				{
					const FTextProperty* Property = FindFProperty<FTextProperty>(Struct, Field.Name);

					if (!Property)
						continue;

					FTextSlot& Slot = Slots.AddDefaulted_GetRef();
					Slot.Key = FString::Printf(TEXT("%s/%s/%s"), Kind.Name, *Entry.Id, Field.Name);
					Slot.Location = Kind.ArrayName ? FString::Printf(TEXT("%s > %s > %s"), *Asset.GetName(), Kind.ArrayName, Field.Name) : FString::Printf(TEXT("%s > %s"), *Asset.GetName(), Field.Name);
					Slot.bIsFormat = Field.bIsFormat;
					Slot.Text = Property->GetPropertyValuePtr_InContainer(Entry.Container);
					Slot.Owner = &Asset;
				}
			}
		}

		return Slots;
	}

	// 開いているレベルに置かれたActorなど、作成済みのものにも反映する。残すと、レベルを保存したときに古い文章が個別の設定として残る。
	void UpdateInstances(UObject& Defaults, const FText& Slot, const FText& NewText)
	{
		const int64 Offset = reinterpret_cast<const uint8*>(&Slot) - reinterpret_cast<const uint8*>(&Defaults);

		// 配列の要素は別のメモリにあるため、位置からは求められない。
		if (Offset < 0 || Offset >= Defaults.GetClass()->GetPropertiesSize())
			return;

		TArray<UObject*> Instances;
		Defaults.GetArchetypeInstances(Instances);

		for (UObject* Instance : Instances)
		{
			FText& Text = *reinterpret_cast<FText*>(reinterpret_cast<uint8*>(Instance) + Offset);

			// 個別に変えてある文章は残す。
			if (!Text.EqualTo(Slot))
				continue;

			// Class Defaultsと同じ値に戻るだけなので、レベルを未保存の状態にしない。
			Instance->Modify(false);
			Text = NewText;
		}
	}

	bool IsListed(TConstArrayView<const TCHAR*> Paths, const FString& Path)
	{
		return Paths.ContainsByPredicate([&Path](const TCHAR* Listed) { return Path == Listed; });
	}
}

TConstArrayView<const TCHAR*> BoarUITextAsset::GetSyncedAssetPaths()
{
	return SyncedAssetPaths;
}

TArray<FString> BoarUITextAsset::FindWidgetBlueprintPaths()
{
	FARFilter Filter;
	Filter.PackagePaths.Add(TEXT("/Game/REBoarGetch"));
	Filter.bRecursivePaths = true;
	Filter.ClassPaths.Add(UWidgetBlueprint::StaticClass()->GetClassPathName());
	IAssetRegistry& Registry = IAssetRegistry::GetChecked();
	Registry.WaitForCompletion();
	TArray<FAssetData> Assets;
	Registry.GetAssets(Filter, Assets);
	TArray<FString> Paths;

	for (const FAssetData& Asset : Assets)
	{
		const FString Path = Asset.PackageName.ToString();

		if (!Path.Contains(TEXT("/Unused/")) && !Path.Contains(TEXT("/Dev/")))
			Paths.Add(Path);
	}

	Paths.Sort();
	return Paths;
}

TArray<UObject*> BoarUITextAsset::LoadSyncedAssets(FBoarTuningReport& Report)
{
	TArray<UObject*> Assets;
	auto Load = [&Report](const TCHAR* Path)
	{
		UObject* Asset = LoadObject<UObject>(nullptr, *FString::Printf(TEXT("%s.%s"), Path, *FPackageName::GetShortName(Path)));

		if (!Asset)
			Report.Error(FString::Printf(TEXT("対象のアセットを読み込めません：%s"), Path));

		return Asset;
	};

	for (const TCHAR* Path : SyncedAssetPaths)
	{
		if (UObject* Asset = Load(Path))
			Assets.Add(Asset);
	}

	TArray<FString> BlueprintPaths = BoarUITextAsset::FindWidgetBlueprintPaths();

	for (const TCHAR* Path : SyncedBlueprintPaths)
		BlueprintPaths.Add(Path);

	for (const FString& Path : BlueprintPaths)
	{
		UObject* Asset = Load(*Path);

		if (!Asset)
			continue;

		// 文章のないWBPまで対象にすると、関係のない未保存の変更で取り込みが止まる。問題があるものは、読み取るときに報告する。
		FBoarTuningReport Check;

		if (!CollectSlots(*Asset, Check).IsEmpty() || Check.HasErrors())
			Assets.Add(Asset);
	}

	return Assets;
}

TConstArrayView<const TCHAR*> BoarUITextAsset::GetExcludedAssetPaths()
{
	return ExcludedAssetPaths;
}

TArray<FString> BoarUITextAsset::FindCandidateAssetPaths()
{
	FARFilter Filter;
	Filter.PackagePaths.Add(TEXT("/Game/REBoarGetch"));
	Filter.bRecursivePaths = true;
	Filter.bRecursiveClasses = true;

	for (const FTextKind& Kind : GetKinds())
		Filter.ClassPaths.AddUnique(FTopLevelAssetPath(Kind.ClassPath));

	// Editorの起動直後は走査が終わっておらず、見つかるはずのアセットが抜ける。
	IAssetRegistry& Registry = IAssetRegistry::GetChecked();
	Registry.WaitForCompletion();
	TArray<FAssetData> Assets;
	Registry.GetAssets(Filter, Assets);
	TArray<FString> Paths;

	for (const FAssetData& Asset : Assets)
		Paths.Add(Asset.PackageName.ToString());

	Paths.Sort();
	return Paths;
}

void BoarUITextAsset::WarnUnlistedAssets(const TArray<FString>& CandidatePaths, FBoarTuningReport& Report)
{
	for (const FString& Path : CandidatePaths)
	{
		if (!IsListed(SyncedAssetPaths, Path) && !IsListed(ExcludedAssetPaths, Path))
			Report.Warning(FString::Printf(TEXT("%s は、表示テキストの同期の対象にも対象外にも登録されていません。このDataAssetの文章はCSVに含まれません。"), *Path));
	}
}

FBoarUITextTable BoarUITextAsset::Read(TConstArrayView<UObject*> Assets, FBoarTuningReport& Report)
{
	FBoarUITextTable Table;
	TMap<FString, FString> SeenKeys;

	for (UObject* Asset : Assets)
	{
		for (const FTextSlot& Slot : CollectSlots(*Asset, Report))
		{
			// FNameのIDは大文字小文字を区別しない。TMapの検索も区別しないため、表記だけが違うIDも重複になる。
			if (const FString* Other = SeenKeys.Find(Slot.Key))
			{
				Report.Error(FString::Printf(TEXT("%s：IDが重複しています（%s と %s）。DataAssetで直してください。"), *Slot.Key, **Other, *Slot.Location));
				continue;
			}

			SeenKeys.Add(Slot.Key, Slot.Location);

			if (Slot.Text->IsFromStringTable())
			{
				Report.Error(FString::Printf(TEXT("%s：String Tableを参照しているため、CSVでは扱えません（%s）。"), *Slot.Key, *Slot.Location));
				continue;
			}

			// 書式の組み立て結果などは、元の文章と識別子を保って書き戻す方法がない。
			if (!Slot.Text->IsEmpty() && !Slot.Text->IsCultureInvariant() && FTextInspector::GetTextId(*Slot.Text).IsEmpty())
			{
				Report.Error(FString::Printf(TEXT("%s：NamespaceとKeyがない文章です。DataAssetで入力し直して保存してください（%s）。"), *Slot.Key, *Slot.Location));
				continue;
			}

			// ToStringは現在の言語の訳文を返すため、比較にはSource Stringを使う。
			FBoarUITextRow& Row = Table.AddDefaulted_GetRef();
			Row.Key = Slot.Key;
			Row.Location = Slot.Location;
			Row.Value = FBoarUITextValue{BoarTuningCsv::NormalizeNewLines(GetSource(*Slot.Text))};
			Row.bIsFormat = Slot.bIsFormat;
			Row.Placeholders = BoarUITextValidation::DescribePlaceholders(Slot.Text->IsEmpty() && Slot.NativeText ? GetSource(*Slot.NativeText) : Row.Value->Text, Row.bIsFormat);
		}
	}

	return Table;
}

TMap<FString, FText> BoarUITextAsset::ReadTexts(UObject& Asset)
{
	FBoarTuningReport Unused;
	TMap<FString, FText> Texts;

	for (const FTextSlot& Slot : CollectSlots(Asset, Unused))
		Texts.Add(Slot.Key, *Slot.Text);

	return Texts;
}

void BoarUITextAsset::WriteTexts(UObject& Asset, const TMap<FString, FText>& Texts)
{
	FBoarTuningReport Unused;

	for (const FTextSlot& Slot : CollectSlots(Asset, Unused))
	{
		const FText* Text = Texts.Find(Slot.Key);

		if (!Text)
			continue;

		// 呼び出し側が記録するのはAsset自身だけなので、部品とClass Default Objectはここで記録する。
		for (const TPair<UObject*, FText*>& Target : {TPair<UObject*, FText*>(Slot.Owner, Slot.Text), TPair<UObject*, FText*>(Slot.CompiledOwner, Slot.CompiledText)})
		{
			if (!Target.Value)
				continue;

			if (Target.Key != &Asset)
			{
				Target.Key->SetFlags(RF_Transactional);
				Target.Key->Modify();
			}

			if (Target.Key->HasAnyFlags(RF_ClassDefaultObject))
				UpdateInstances(*Target.Key, *Target.Value, *Text);

			*Target.Value = *Text;
		}
	}

	const UBlueprint* Blueprint = Cast<UBlueprint>(&Asset);

	if (!Blueprint || !Blueprint->GeneratedClass)
		return;

	// 画面を作るときは、C++の既定値と違うと記録された変数だけがコピーされる。記録を作り直さないと、
	// 既定値から初めて変えた文章は、Editorを開き直すまでゲームに出ない。
	TArray<UClass*> Classes;
	GetDerivedClasses(Blueprint->GeneratedClass, Classes);
	Classes.Add(Blueprint->GeneratedClass);

	for (UClass* Class : Classes)
	{
		if (UBlueprintGeneratedClass* GeneratedClass = Cast<UBlueprintGeneratedClass>(Class))
			GeneratedClass->UpdateCustomPropertyListForPostConstruction();
	}
}

FText BoarUITextAsset::MakeEditedText(UObject& Asset, const FText& Current, const FString& NewText)
{
	// 空文字列にNamespaceとKeyを付けても翻訳の対象にならず、IsEmptyの判定にも必要ない。
	if (NewText.IsEmpty())
		return FText::GetEmpty();

	const FTextId Id = FTextInspector::GetTextId(Current);

	// C++の既定値のKeyを使い回すと、同じKeyに2つの原文ができ、翻訳時に区別できなくなる。
	const bool bIsNativeDefault = Asset.IsA<UBlueprint>() && !Current.IsCultureInvariant()
		&& TextNamespaceUtil::ExtractPackageNamespace(Id.GetNamespace().ToString()).IsEmpty();

	if (Current.IsEmpty() || bIsNativeDefault)
	{
		// 詳細パネルでの入力と同じ規則で、パッケージのNamespaceと新しいKeyを付ける。
		FString Namespace;
		FString Key;
		TextNamespaceUtil::GetTextIdForEdit(Asset.GetPackage(), TextNamespaceUtil::ETextEditAction::SourceString, NewText, FString(), FString(), Namespace, Key);
		return FText::AsLocalizable_Advanced(Namespace, Key, *NewText);
	}

	// 「ローカライズしない」設定の文章は、詳細パネルでの編集と同じくその設定を保つ。
	if (Current.IsCultureInvariant())
		return FText::AsCultureInvariant(NewText);

	// 詳細パネルと同じ処理では、パッケージのNamespaceを持たない文章のNamespaceとKeyが作り直されてしまう。
	return FText::AsLocalizable_Advanced(Id.GetNamespace(), Id.GetKey(), *NewText, Current.GetDevNotes());
}
