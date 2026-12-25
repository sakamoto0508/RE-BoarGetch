#include "DataSync/BoarUITextAsset.h"

#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "DataSync/BoarTuningCsv.h"
#include "DataSync/BoarUITextValidation.h"
#include "Engine/Blueprint.h"
#include "Internationalization/TextPackageNamespaceUtil.h"
#include "Misc/PackageName.h"
#include "UObject/EnumProperty.h"
#include "UObject/Package.h"
#include "UObject/TextProperty.h"
#include "UObject/UnrealType.h"

namespace
{
	const TCHAR* const SyncedAssetPaths[] = {
		TEXT("/Game/REBoarGetch/Levels/Tutorial/DA_TutorialCatalog"),
		TEXT("/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config"),
		TEXT("/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage02StageConfig"),
		TEXT("/Game/REBoarGetch/DataAssets/Gadget/DA_Gadget"),
		TEXT("/Game/REBoarGetch/DataAssets/Gadget/DA_Gadget_BoarRadar"),
	};

	/** Class Defaultsの文章を同期するWBP。CSVではDataAssetの後に並ぶ。 */
	const TCHAR* const SyncedWidgetPaths[] = {
		TEXT("/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetLoadout_CRT"),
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

	/** WBPのClass Defaultsにある、文章だけを集めた構造体。中のFTextはすべて同期する。 */
	struct FScreenTexts
	{
		/** 構造体を持つWidgetのC++クラス。 */
		const TCHAR* ClassPath;

		/** 構造体の変数名。 */
		const TCHAR* StructName;
	};

	const FScreenTexts ScreenTexts[] = {
		{TEXT("/Script/REBoarGetch.BoarLoadoutWidget"), TEXT("Texts")},
	};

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

		/** DataAsset内のFText。 */
		FText* Text = nullptr;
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

	void CollectScreenSlots(UObject& Asset, TArray<FTextSlot>& Slots, FBoarTuningReport& Report)
	{
		for (const FScreenTexts& Screen : ScreenTexts)
		{
			if (!Asset.GetClass()->IsChildOf(FindObject<UClass>(nullptr, Screen.ClassPath)))
				continue;

			const FStructProperty* Struct = FindFProperty<FStructProperty>(Asset.GetClass(), Screen.StructName);

			if (!Struct)
			{
				Report.Error(FString::Printf(TEXT("%s に、構造体「%s」がないか、型が変わっています。同期コードの修正が必要です。"), *Asset.GetClass()->GetName(), Screen.StructName));
				continue;
			}

			const UObject* Blueprint = Asset.GetClass()->ClassGeneratedBy;
			const FString Id = Blueprint ? Blueprint->GetName() : Asset.GetClass()->GetName();

			for (TFieldIterator<FTextProperty> Property(Struct->Struct); Property; ++Property)
			{
				FTextSlot& Slot = Slots.AddDefaulted_GetRef();
				Slot.Key = FString::Printf(TEXT("Screen/%s/%s"), *Id, *Property->GetName());
				Slot.Location = FString::Printf(TEXT("%s > Class Defaults > %s > %s"), *Id, Screen.StructName, *Property->GetName());
				Slot.Text = Property->ContainerPtrToValuePtr<FText>(Struct->ContainerPtrToValuePtr<void>(&Asset));

				// どの項目を書式として使うかはC++側にしかないが、置き換わる目印があるものは必ず書式として使われる。
				const FString* Source = FTextInspector::GetSourceString(*Slot.Text);
				Slot.bIsFormat = Source && !BoarUITextValidation::DescribePlaceholders(*Source, false).IsEmpty();
			}
		}
	}

	TArray<FTextSlot> CollectSlots(UObject& Asset, FBoarTuningReport& Report)
	{
		TArray<FTextSlot> Slots;
		CollectScreenSlots(Asset, Slots, Report);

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
				}
			}
		}

		return Slots;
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

	for (const TCHAR* Path : SyncedWidgetPaths)
	{
		UObject* Asset = Load(Path);

		if (!Asset)
			continue;

		const UBlueprint* Blueprint = Cast<UBlueprint>(Asset);

		if (Blueprint && Blueprint->GeneratedClass)
			Assets.Add(Blueprint->GeneratedClass->GetDefaultObject());
		else
			Report.Error(FString::Printf(TEXT("%s のClass Defaultsを取得できません。WBPを開いてCompileしてください。"), Path));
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
			const FString* Source = FTextInspector::GetSourceString(*Slot.Text);
			FBoarUITextRow& Row = Table.AddDefaulted_GetRef();
			Row.Key = Slot.Key;
			Row.Location = Slot.Location;
			Row.Value = FBoarUITextValue{Source ? BoarTuningCsv::NormalizeNewLines(*Source) : FString()};
			Row.bIsFormat = Slot.bIsFormat;
			Row.Placeholders = BoarUITextValidation::DescribePlaceholders(Row.Value->Text, Row.bIsFormat);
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
		if (const FText* Text = Texts.Find(Slot.Key))
			*Slot.Text = *Text;
	}
}

FText BoarUITextAsset::MakeEditedText(UObject& Asset, const FText& Current, const FString& NewText)
{
	const FTextId Id = FTextInspector::GetTextId(Current);

	// C++の既定値のKeyを使い回すと、同じKeyに2つの原文ができ、翻訳時に区別できなくなる。
	const bool bIsNativeDefault = Asset.HasAnyFlags(RF_ClassDefaultObject) && !Current.IsCultureInvariant()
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
