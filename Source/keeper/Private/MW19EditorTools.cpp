// Herramientas solo de editor.
//
// cg_importWeaponAnims <carpeta_seanim> <ruta_malla_skel> <carpeta_destino_/Game> [huesos_en_ref,...]
//   Importa todos los .seanim de la carpeta sobre el esqueleto de la malla indicada (por ejemplo el
//   receiver de la Kastov). Sirve para tener la versión "de arma" de cada clip (cerrojo, cargador,
//   martillo...): los clips de los brazos perdieron esas pistas porque se importaron sobre el
//   esqueleto de los brazos. Las rutas no pueden tener espacios.
//
//   Lee el .seanim con el mismo criterio que el importador del plugin IWToUE (mismos ejes y misma
//   interpolación de claves), sin su ventana de opciones, y además bakea la conversión del nodo
//   RefPoseConvert (SeAnimModule): en estos clips la traslación es un delta sobre la pose de
//   referencia y la rotación es absoluta. Así el resultado es el mismo que MDA -> RefPoseConvert en
//   el ABP, y el clip se puede reproducir directo en el arma.

#include "CoreMinimal.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"

#if WITH_EDITOR
#include "keeper.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Animation/AnimSequence.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"

// cg_matWpo <ruta del material>: conecta a World Position Offset la expresión con Desc = "WPO". Python (5.5) no expone esa
// entrada del material. La usa Scripts/materials/iw9_masters.py.
static FAutoConsoleCommand GMatWpoCmd(TEXT("cg_matWpo"), TEXT("Conecta la expresión con Desc \"WPO\" a World Position Offset del material indicado."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		UMaterial* M = Args.Num() > 0 ? LoadObject<UMaterial>(nullptr, *Args[0]) : nullptr;
		if (!M) { UE_LOG(LogTemp, Error, TEXT("[MATWPO] no se pudo cargar el material")); return; }
		for (UMaterialExpression* E : M->GetExpressions())
		{
			if (E && E->Desc == TEXT("WPO"))
			{
				M->GetEditorOnlyData()->WorldPositionOffset.Connect(0, E);
				UE_LOG(LogTemp, Display, TEXT("[MATWPO] %s <- %s"), *M->GetName(), *E->GetName());
				return;
			}
		}
		UE_LOG(LogTemp, Error, TEXT("[MATWPO] %s no tiene una expresión con Desc WPO"), *M->GetName());
	}));

namespace
{
	struct FSeKey3 { uint32 Frame; FVector3f V; };
	struct FSeKeyQ { uint32 Frame; FQuat4f Q; };
	struct FSeBone { FString Name; TArray<FSeKey3> Pos; TArray<FSeKeyQ> Rot; TArray<FSeKey3> Scl; };
	struct FSeAnimData { float FrameRate = 30.f; uint32 FrameCount = 0; TArray<FSeBone> Bones; };

	// Lector mínimo del formato SEAnim (igual que FSeAnim del plugin IWToUE).
	bool ParseSeAnim(const TArray<uint8>& Data, FSeAnimData& Out)
	{
		int64 P = 0;
		auto Has = [&](int64 N) { return P + N <= Data.Num(); };
		auto U8 = [&]() { return Has(1) ? Data[P++] : uint8(0); };
		auto U16 = [&]() { uint16 V = 0; if (Has(2)) { FMemory::Memcpy(&V, &Data[P], 2); P += 2; } return V; };
		auto U32 = [&]() { uint32 V = 0; if (Has(4)) { FMemory::Memcpy(&V, &Data[P], 4); P += 4; } return V; };
		auto F32 = [&]() { float V = 0; if (Has(4)) { FMemory::Memcpy(&V, &Data[P], 4); P += 4; } return V; };
		auto Str = [&]() { FString S; while (Has(1) && Data[P] != 0) { S.AppendChar(TCHAR(Data[P++])); } P++; return S; };

		if (!Has(6) || FMemory::Memcmp(&Data[0], "SEAnim", 6) != 0) return false;
		P = 6;
		U16(); U16();          // versión, tamaño del header
		U8(); U8();            // tipo, loop
		const uint8 DataFlag = U8();
		U8(); U16();           // reservados
		Out.FrameRate = F32();
		Out.FrameCount = U32();
		const uint32 BoneCount = U32();
		const uint8 Modifiers = U8();
		P += 3;                // reservado
		U32();                 // notificaciones

		TArray<FString> Names;
		for (uint32 i = 0; i < BoneCount; ++i) Names.Add(Str());
		for (uint8 i = 0; i < Modifiers; ++i) { if (BoneCount <= 0xFF) U8(); else U16(); U8(); }

		auto ReadFrame = [&]() -> uint32 { return Out.FrameCount <= 0xFF ? U8() : (Out.FrameCount <= 0xFFFF ? U16() : U32()); };
		for (uint32 b = 0; b < BoneCount; ++b)
		{
			FSeBone Bone;
			Bone.Name = Names[b];
			U8(); // flag por hueso
			if (DataFlag & 1)
			{
				const uint32 N = ReadFrame();
				for (uint32 k = 0; k < N; ++k) { FSeKey3 K; K.Frame = ReadFrame(); K.V.X = F32(); K.V.Y = F32(); K.V.Z = F32(); Bone.Pos.Add(K); }
			}
			if (DataFlag & 2)
			{
				const uint32 N = ReadFrame();
				for (uint32 k = 0; k < N; ++k) { FSeKeyQ K; K.Frame = ReadFrame(); K.Q.X = F32(); K.Q.Y = F32(); K.Q.Z = F32(); K.Q.W = F32(); Bone.Rot.Add(K); }
			}
			if (DataFlag & 4)
			{
				const uint32 N = ReadFrame();
				for (uint32 k = 0; k < N; ++k) { FSeKey3 K; K.Frame = ReadFrame(); K.V.X = F32(); K.V.Y = F32(); K.V.Z = F32(); Bone.Scl.Add(K); }
			}
			Out.Bones.Add(MoveTemp(Bone));
		}
		return true;
	}

	// Muestrea claves dispersas a un valor por frame (constante antes de la primera, lineal entre claves).
	template <typename TKey, typename TVal, typename TGet>
	TArray<TVal> Sample(const TArray<TKey>& Keys, int32 NumKeys, TVal Default, TGet Get)
	{
		TArray<TVal> Out;
		Out.Reserve(NumKeys);
		for (int32 f = 0; f < NumKeys; ++f)
		{
			if (Keys.Num() == 0) { Out.Add(Default); continue; }
			int32 Next = 0;
			while (Next < Keys.Num() && (int32)Keys[Next].Frame < f) ++Next;
			if (Next == 0) { Out.Add(Get(Keys[0])); continue; }
			if (Next >= Keys.Num()) { Out.Add(Get(Keys.Last())); continue; }
			const TKey& A = Keys[Next - 1];
			const TKey& B = Keys[Next];
			const float T = B.Frame > A.Frame ? float(f - (int32)A.Frame) / float(B.Frame - A.Frame) : 1.f;
			if constexpr (std::is_same_v<TVal, FQuat4f>) { Out.Add(FQuat4f::Slerp(Get(A), Get(B), T)); } // camino corto y normalizado (Lerp por componentes tiembla)
			else { Out.Add(FMath::Lerp(Get(A), Get(B), T)); }
		}
		return Out;
	}
}

// Rotación de IW (Y hacia la izquierda) a UE: espejo del eje Y. El modo 4 lo hace en cuaternión, sin pasar por
// ángulos de Euler (que se rompen cerca de pitch ±90° y hacen temblar el arma cuando queda vertical).
static FQuat4f ConvertSeRot(const FQuat4f& Q, int32 Mode)
{
	switch (Mode)
	{
	case 1: return Q;
	case 2: return FQuat4f(Q.X, -Q.Y, Q.Z, Q.W);
	case 3: return FQuat4f(-Q.X, -Q.Y, -Q.Z, Q.W);
	case 4: return FQuat4f(-Q.X, Q.Y, -Q.Z, Q.W).GetNormalized();
	default: { FRotator3f R = Q.Rotator(); R.Yaw *= -1.f; R.Roll *= -1.f; return R.Quaternion(); }
	}
}

static TAutoConsoleVariable<int32> CVarImportSmooth(TEXT("cg_importSmooth"), 1,
	TEXT("Pasadas de suavizado 1-2-1 por cuadro al importar (quita el ruido cuadro a cuadro de los xanims que hace temblar el arma). 0 = sin suavizar."), ECVF_Default);

// Suavizado 1-2-1 de una pista muestreada por cuadro. Anula la alternancia cuadro a cuadro (ruido de los
// xanims) y casi no toca el movimiento real. Los cuadros con rotación identidad (= "usar la referencia" para el
// RefPoseConvert) se dejan tal cual y no se mezclan con los vecinos.
static void SmoothTrack(TArray<FVector3f>& Pos, TArray<FQuat4f>& Rot, bool bHasRot)
{
	const int32 Passes = FMath::Clamp(CVarImportSmooth.GetValueOnGameThread(), 0, 8);
	const int32 N = FMath::Min(Pos.Num(), Rot.Num());
	for (int32 Pass = 0; Pass < Passes && N > 2; ++Pass)
	{
		const TArray<FVector3f> P0 = Pos; const TArray<FQuat4f> R0 = Rot;
		for (int32 i = 1; i < N - 1; ++i)
		{
			if (FVector3f::Dist(P0[i - 1], P0[i + 1]) < 20.f) Pos[i] = (P0[i - 1] + P0[i] * 2.f + P0[i + 1]) * 0.25f; // no suaviza saltos (cargadores que se esconden)
			if (!bHasRot || R0[i].IsIdentity() || R0[i - 1].IsIdentity() || R0[i + 1].IsIdentity()) continue;
			FQuat4f A = R0[i - 1], C = R0[i + 1]; const FQuat4f& B = R0[i];
			if ((A | B) < 0.f) A = A * -1.f;
			if ((C | B) < 0.f) C = C * -1.f;
			Rot[i] = FQuat4f(A.X + 2.f * B.X + C.X, A.Y + 2.f * B.Y + C.Y, A.Z + 2.f * B.Z + C.Z, A.W + 2.f * B.W + C.W).GetNormalized();
		}
	}
}

static TAutoConsoleVariable<int32> CVarImportRotMode(TEXT("cg_importRotMode"), 4,
	TEXT("Conversion de rotaciones al importar seanim: 0 = como IWToUE (yaw/roll invertidos), 1 = cruda, 2 = Y invertida, 3 = inversa cruda, 4 = espejo exacto en cuaternión (-x, y, -z, w): igual que 0 pero sin saltos cuando el arma queda vertical (gimbal lock)."));

static TAutoConsoleVariable<int32> CVarImportRaw(TEXT("cg_importRaw"), 0,
	TEXT("1 = importar como IWToUE (claves crudas, sin bakear RefPoseConvert, todos los huesos): para clips de brazos que pasan por MDA/RefPoseConvert en el ABP."));
static TAutoConsoleVariable<int32> CVarImportKeepGun(TEXT("cg_importKeepGun"), 0,
	TEXT("1 = también anima j_gun y la raíz (tag_origin) al bakear: clips del cuerpo de tercera persona (j_gun es el socket del arma; la raíz trae el avance del clip, que el cuerpo usa para la velocidad de reproducción y no aplica)."));
static TAutoConsoleVariable<FString> CVarImportOnly(TEXT("cg_importOnly"), TEXT(""),
	TEXT("Si no está vacío, solo se importan los .seanim con estos nombres (sin extensión, separados por coma)."));

static void ImportWeaponAnims(const TArray<FString>& Args)
{
	const int32 RotMode = CVarImportRotMode.GetValueOnGameThread();
	const bool bRaw = CVarImportRaw.GetValueOnGameThread() != 0;
	TArray<FString> OnlyNames;
	CVarImportOnly.GetValueOnGameThread().ParseIntoArray(OnlyNames, TEXT(","), true);
	if (Args.Num() < 3)
	{
		UE_LOG(LogKeeper, Warning, TEXT("[IMPORT] Uso: cg_importWeaponAnims <carpeta_seanim> <malla> <destino>"));
		return;
	}
	const FString SrcDir = Args[0];
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *Args[1]);
	USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : LoadObject<USkeleton>(nullptr, *Args[1]);
	const FString DestDir = Args[2];
	// 4º argumento opcional: huesos (separados por coma) que quedan en la pose de referencia. Para una
	// pieza pegada a un socket del receiver (el cargador en tag_mag_attach) ese hueso ya lo mueve el
	// receiver; si lo animáramos también, la pieza se movería el doble y la mano no la agarraría bien.
	TArray<FString> KeepAtRef;
	if (Args.Num() > 3) { Args[3].ParseIntoArray(KeepAtRef, TEXT(","), true); }
	if (!Skeleton)
	{
		UE_LOG(LogKeeper, Error, TEXT("[IMPORT] No encontré la malla/esqueleto %s"), *Args[1]);
		return;
	}
	const FReferenceSkeleton& RefSkel = Skeleton->GetReferenceSkeleton();
	const TArray<FTransform>& RefPose = RefSkel.GetRefBonePose();

	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *FPaths::Combine(SrcDir, TEXT("*.seanim")), true, false);
	int32 Count = 0;
	for (const FString& File : Files)
	{
		TArray<uint8> Bytes;
		FSeAnimData Anim;
		if (!FFileHelper::LoadFileToArray(Bytes, *FPaths::Combine(SrcDir, File)) || !ParseSeAnim(Bytes, Anim) || Anim.FrameCount == 0)
		{
			UE_LOG(LogKeeper, Warning, TEXT("[IMPORT] No pude leer %s"), *File);
			continue;
		}

		const FString Name = FPaths::GetBaseFilename(File);
		if (OnlyNames.Num() > 0 && !OnlyNames.Contains(Name))
		{
			continue;
		}
		const FString PackageName = DestDir / Name;
		UPackage* Package = CreatePackage(*PackageName);
		UAnimSequence* Seq = NewObject<UAnimSequence>(Package, FName(*Name), RF_Public | RF_Standalone);
		Seq->SetSkeleton(Skeleton);
		IAnimationDataController& Controller = Seq->GetController();
		Controller.OpenBracket(FText::FromString(TEXT("Importar seanim")), false);
		Controller.InitializeModel();
		Seq->ResetAnimation();
		Controller.SetFrameRate(FFrameRate(FMath::RoundToInt(Anim.FrameRate), 1), false);
		Controller.SetNumberOfFrames(FFrameNumber((int32)Anim.FrameCount), false);
		const int32 NumKeys = Seq->GetDataModel()->GetNumberOfKeys();

		int32 Tracks = 0;
		if (bRaw)
		{
			// Igual que IWToUE: claves crudas en todas las pistas del esqueleto; las que no vienen en el
			// seanim quedan en cero/identidad (el RefPoseConvert del ABP les devuelve la referencia).
			TSet<FName> Written;
			for (const FSeBone& Bone : Anim.Bones)
			{
				const FName BoneName(*Bone.Name);
				if (RefSkel.FindBoneIndex(BoneName) == INDEX_NONE) continue;
				TArray<FVector3f> Pos = Sample<FSeKey3, FVector3f>(Bone.Pos, NumKeys, FVector3f::ZeroVector,
					[](const FSeKey3& K) { return FVector3f(K.V.X, -K.V.Y, K.V.Z); });
				TArray<FQuat4f> Rot = Sample<FSeKeyQ, FQuat4f>(Bone.Rot, NumKeys, FQuat4f::Identity,
					[RotMode](const FSeKeyQ& K) { return ConvertSeRot(K.Q, RotMode); });
				TArray<FVector3f> Scl = Sample<FSeKey3, FVector3f>(Bone.Scl, NumKeys, FVector3f::OneVector, [](const FSeKey3& K) { return K.V; });
				SmoothTrack(Pos, Rot, Bone.Rot.Num() > 0);
				Controller.AddBoneCurve(BoneName, false);
				Controller.SetBoneTrackKeys(BoneName, Pos, Rot, Scl, false);
				Written.Add(BoneName);
				++Tracks;
			}
			for (int32 b = 0; b < RefSkel.GetNum(); ++b)
			{
				const FName BoneName = RefSkel.GetBoneName(b);
				if (Written.Contains(BoneName)) continue;
				TArray<FVector3f> Pos; Pos.Init(FVector3f::ZeroVector, NumKeys);
				TArray<FQuat4f> Rot; Rot.Init(FQuat4f::Identity, NumKeys);
				TArray<FVector3f> Scl; Scl.Init(FVector3f::OneVector, NumKeys);
				Controller.AddBoneCurve(BoneName, false);
				Controller.SetBoneTrackKeys(BoneName, Pos, Rot, Scl, false);
			}
		}
		else
		for (const FSeBone& Bone : Anim.Bones)
		{
			const int32 BoneIndex = RefSkel.FindBoneIndex(FName(*Bone.Name));
			// j_gun (raíz del arma) y la raíz ya los mueve la mano a la que está pegada el arma: si los
			// animáramos acá también, el arma se movería dos veces. Quedan en la pose de referencia.
			// En el cuerpo de tercera persona (cg_importKeepGun 1) j_gun SÍ se anima: es el socket del arma TP.
			if (BoneIndex < 0 || (BoneIndex == 0 && CVarImportKeepGun.GetValueOnGameThread() == 0) || (Bone.Name == TEXT("j_gun") && CVarImportKeepGun.GetValueOnGameThread() == 0) || KeepAtRef.Contains(Bone.Name))
			{
				continue;
			}
			const FTransform& Ref = RefPose[BoneIndex];
			// Mismos ejes que el importador de IWToUE: Y de la posición invertido, yaw y roll invertidos.
			TArray<FVector3f> Pos = Sample<FSeKey3, FVector3f>(Bone.Pos, NumKeys, FVector3f::ZeroVector,
				[](const FSeKey3& K) { return FVector3f(K.V.X, -K.V.Y, K.V.Z); });
			TArray<FQuat4f> Rot = Sample<FSeKeyQ, FQuat4f>(Bone.Rot, NumKeys, FQuat4f::Identity,
				[RotMode](const FSeKeyQ& K) { return ConvertSeRot(K.Q, RotMode); });
			TArray<FVector3f> Scl = Sample<FSeKey3, FVector3f>(Bone.Scl, NumKeys, FVector3f::OneVector,
				[](const FSeKey3& K) { return K.V; });
			SmoothTrack(Pos, Rot, Bone.Rot.Num() > 0);
			// RefPoseConvert: traslación = referencia + delta; rotación = la del clip (o la de referencia).
			for (int32 k = 0; k < NumKeys; ++k)
			{
				Pos[k] = FVector3f(Ref.GetTranslation()) + Pos[k];
				Rot[k] = Bone.Rot.Num() > 0 && !Rot[k].IsIdentity() ? Rot[k].GetNormalized() : FQuat4f(Ref.GetRotation());
				Scl[k] = Bone.Scl.Num() > 0 ? Scl[k] : FVector3f(Ref.GetScale3D());
			}
			Controller.AddBoneCurve(FName(*Bone.Name), false);
			Controller.SetBoneTrackKeys(FName(*Bone.Name), Pos, Rot, Scl, false);
			++Tracks;
		}
		Controller.NotifyPopulated();
		Controller.CloseBracket(false);

		FAssetRegistryModule::AssetCreated(Seq);
		Package->MarkPackageDirty();
		const FString FilePath = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		UPackage::SavePackage(Package, Seq, *FilePath, SaveArgs);
		++Count;
		UE_LOG(LogKeeper, Display, TEXT("[IMPORT] %s -> %s (%.2f s, %d pistas)"), *File, *PackageName, Seq->GetPlayLength(), Tracks);
	}
	UE_LOG(LogKeeper, Display, TEXT("[IMPORT] %d clips importados sobre %s"), Count, *Skeleton->GetName());
}

static FAutoConsoleCommand GImportWeaponAnimsCommand(
	TEXT("cg_importWeaponAnims"),
	TEXT("Importa .seanim sobre el esqueleto de una malla: cg_importWeaponAnims <carpeta> <malla> <destino /Game/...>"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&ImportWeaponAnims));

// ---------------- Modify Bone del hombro izquierdo antes del IK de la mano izquierda ----------------
#include "Animation/AnimBlueprint.h"
#include "AnimGraphNode_TwoBoneIK.h"
#include "AnimGraphNode_ModifyBone.h"
#include "EdGraph/EdGraph.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/BlueprintEditorUtils.h"

// cg_addShoulderNode [ruta ABP] [hueso]: agrega (una sola vez) un Modify Bone aditivo en espacio de hueso
// sobre el hueso dado, conectado justo antes del Two Bone IK de j_wrist_le. La rotación la escribe el
// juego en tiempo real (UMW19WeaponAnimInstance), así que el nodo queda en 0 en el asset.
static void AddShoulderNode(const TArray<FString>& Args)
{
	const FString Path = Args.Num() > 0 ? Args[0] : TEXT("/Game/_main/placeholder/anim/agent/ABP_Arms.ABP_Arms");
	const FName Bone = Args.Num() > 1 ? FName(*Args[1]) : FName(TEXT("j_shoulder_le"));
	UAnimBlueprint* ABP = LoadObject<UAnimBlueprint>(nullptr, *Path);
	if (!ABP) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré %s"), *Path); return; }

	TArray<UEdGraph*> Graphs;
	ABP->GetAllGraphs(Graphs);
	for (UEdGraph* G : Graphs)
	{
		for (UEdGraphNode* N : G->Nodes)
		{
			if (const UAnimGraphNode_ModifyBone* MB = Cast<UAnimGraphNode_ModifyBone>(N))
			{
				if (MB->Node.BoneToModify.BoneName == Bone) { UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] ya existe un Modify Bone sobre %s"), *Bone.ToString()); return; }
			}
		}
	}
	for (UEdGraph* G : Graphs)
	{
		for (UEdGraphNode* N : G->Nodes)
		{
			UAnimGraphNode_TwoBoneIK* IK = Cast<UAnimGraphNode_TwoBoneIK>(N);
			if (!IK || IK->Node.IKBone.BoneName != FName(TEXT("j_wrist_le"))) continue;
			UEdGraphPin* IKIn = nullptr;
			for (UEdGraphPin* P : IK->Pins) { if (P->Direction == EGPD_Input && P->PinType.PinCategory == TEXT("struct") && P->PinName == TEXT("ComponentPose")) IKIn = P; }
			if (!IKIn || IKIn->LinkedTo.Num() != 1) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] la entrada del IK no tiene un solo link")); return; }
			UEdGraphPin* Source = IKIn->LinkedTo[0];

			FGraphNodeCreator<UAnimGraphNode_ModifyBone> Creator(*G);
			UAnimGraphNode_ModifyBone* MB = Creator.CreateNode();
			MB->Node.BoneToModify.BoneName = Bone;
			MB->Node.TranslationMode = BMM_Ignore;
			MB->Node.RotationMode = BMM_Additive;
			MB->Node.RotationSpace = BCS_BoneSpace;
			MB->Node.ScaleMode = BMM_Ignore;
			MB->NodePosX = IK->NodePosX - 320;
			MB->NodePosY = IK->NodePosY + 220;
			Creator.Finalize();

			UEdGraphPin* MBIn = nullptr; UEdGraphPin* MBOut = nullptr;
			for (UEdGraphPin* P : MB->Pins)
			{
				if (P->Direction == EGPD_Input && P->PinName == TEXT("ComponentPose")) MBIn = P;
				if (P->Direction == EGPD_Output) MBOut = P;
			}
			if (!MBIn || !MBOut) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] pines del Modify Bone no encontrados")); return; }
			Source->BreakLinkTo(IKIn);
			Source->MakeLinkTo(MBIn);
			MBOut->MakeLinkTo(IKIn);

			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(ABP);
			FKismetEditorUtilities::CompileBlueprint(ABP);
			UPackage* Pkg = ABP->GetOutermost();
			FSavePackageArgs SaveArgs; SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			const bool bOk = UPackage::SavePackage(Pkg, ABP, *FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension()), SaveArgs);
			UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] Modify Bone sobre %s agregado antes del IK de j_wrist_le (grafo %s). Guardado=%d"), *Bone.ToString(), *G->GetName(), bOk);
			return;
		}
	}
	UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré el Two Bone IK de j_wrist_le"));
}

static FAutoConsoleCommand GAddShoulderNodeCommand(
	TEXT("cg_addShoulderNode"),
	TEXT("Agrega un Modify Bone (hombro izquierdo) antes del IK de la mano izquierda en ABP_Arms."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&AddShoulderNode));

#include "K2Node_CallFunction.h"

// cg_abpCleanPrints [ruta ABP]: saca los nodos Print String/Print Text de los grafos de eventos (escribían varias líneas de log por personaje y
// por cuadro) y deja unidos los cables de ejecución. También los nodos puros que solo alimentaban a esos avisos.
static void CleanPrints(const TArray<FString>& Args)
{
	const FString Path = Args.Num() > 0 ? Args[0] : TEXT("/Game/_main/placeholder/anim/agent/ABP_Arms.ABP_Arms");
	UBlueprint* BP = LoadObject<UBlueprint>(nullptr, *Path);
	if (!BP) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré %s"), *Path); return; }
	TArray<UEdGraph*> Graphs;
	BP->GetAllGraphs(Graphs);
	int32 Prints = 0, Loose = 0;
	for (UEdGraph* G : Graphs)
	{
		TArray<UK2Node_CallFunction*> Found;
		for (UEdGraphNode* N : G->Nodes)
		{
			UK2Node_CallFunction* C = Cast<UK2Node_CallFunction>(N);
			const FName Fn = C ? C->FunctionReference.GetMemberName() : NAME_None;
			if (Fn == TEXT("PrintString") || Fn == TEXT("PrintText")) Found.Add(C);
		}
		for (UK2Node_CallFunction* C : Found)
		{
			UEdGraphPin* In = C->GetExecPin();
			UEdGraphPin* Out = C->GetThenPin();
			const TArray<UEdGraphPin*> From = In ? In->LinkedTo : TArray<UEdGraphPin*>();
			UEdGraphPin* To = Out && Out->LinkedTo.Num() ? Out->LinkedTo[0] : nullptr;
			TSet<UEdGraphNode*> Feeders;
			for (UEdGraphPin* P : C->Pins) if (P->Direction == EGPD_Input && P != In) for (UEdGraphPin* L : P->LinkedTo) Feeders.Add(L->GetOwningNode());
			C->BreakAllNodeLinks();
			for (UEdGraphPin* P : From) if (To) P->MakeLinkTo(To);
			G->RemoveNode(C);
			++Prints;
			// Lo que quedó suelto: nodos puros sin nadie que use sus salidas.
			while (Feeders.Num())
			{
				UEdGraphNode* N = *Feeders.CreateIterator();
				Feeders.Remove(N);
				const UK2Node* K = Cast<UK2Node>(N);
				if (!K || !K->IsNodePure() || N->Pins.ContainsByPredicate([](const UEdGraphPin* P) { return P->Direction == EGPD_Output && P->LinkedTo.Num() > 0; })) continue;
				for (UEdGraphPin* P : N->Pins) for (UEdGraphPin* L : P->LinkedTo) Feeders.Add(L->GetOwningNode());
				N->BreakAllNodeLinks();
				G->RemoveNode(N);
				++Loose;
			}
		}
		if (Found.Num())
		{
			UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] %s: %d avisos afuera; quedan:"), *G->GetName(), Found.Num());
			for (const UEdGraphNode* N : G->Nodes) UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT]   %s"), *N->GetNodeTitle(ENodeTitleType::ListView).ToString());
		}
	}
	if (Prints == 0) { UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] %s no tiene avisos"), *BP->GetName()); return; }
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
	FKismetEditorUtilities::CompileBlueprint(BP);
	UPackage* Pkg = BP->GetPackage();
	Pkg->MarkPackageDirty();
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bOk = UPackage::SavePackage(Pkg, BP, *FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension()), SaveArgs);
	UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] %s: %d avisos y %d nodos sueltos afuera. Estado %d, guardado=%d"), *BP->GetName(), Prints, Loose, (int32)BP->Status, bOk);
}

static FAutoConsoleCommand GCleanPrintsCommand(TEXT("cg_abpCleanPrints"), TEXT("Saca los nodos Print String de un blueprint (por defecto ABP_Arms): cg_abpCleanPrints [ruta]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&CleanPrints));

#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_LocalToComponentSpace.h"
#include "AnimGraphNode_ComponentToLocalSpace.h"

// cg_addShoulderIK: al final del AnimGraph (justo antes de Output Pose, o sea después del RefPoseConvert)
// agrega LocalToComponent -> Modify Bone (j_shoulder_le, aditivo) -> Two Bone IK (j_wrist_le, efector en
// espacio de j_gun) -> ComponentToLocal. Todo en 0 en el asset: el juego mueve el hombro según el pitch y
// enciende el IK solo fuera de las acciones.
static void AddShoulderIK(const TArray<FString>& Args)
{
	const FString Path = Args.Num() > 0 ? Args[0] : TEXT("/Game/_main/placeholder/anim/agent/ABP_Arms.ABP_Arms");
	UAnimBlueprint* ABP = LoadObject<UAnimBlueprint>(nullptr, *Path);
	if (!ABP) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré %s"), *Path); return; }
	TArray<UEdGraph*> Graphs;
	ABP->GetAllGraphs(Graphs);
	for (UEdGraph* G : Graphs)
	{
		for (UEdGraphNode* N : G->Nodes)
		{
			const UAnimGraphNode_TwoBoneIK* IK = Cast<UAnimGraphNode_TwoBoneIK>(N);
			if (IK && IK->Node.IKBone.BoneName == FName(TEXT("j_wrist_le")) && IK->Node.EffectorLocationSpace == BCS_BoneSpace)
			{
				UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] el IK final ya existe")); return;
			}
		}
	}
	for (UEdGraph* G : Graphs)
	{
		for (UEdGraphNode* N : G->Nodes)
		{
			UAnimGraphNode_Root* Root = Cast<UAnimGraphNode_Root>(N);
			if (!Root || G->GetFName() != FName(TEXT("AnimGraph"))) continue;
			UEdGraphPin* RootIn = nullptr;
			for (UEdGraphPin* P : Root->Pins) { if (P->Direction == EGPD_Input) RootIn = P; }
			if (!RootIn || RootIn->LinkedTo.Num() != 1) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] Output Pose sin un solo link")); return; }
			UEdGraphPin* Source = RootIn->LinkedTo[0];

			auto PinOf = [](UEdGraphNode* Node, EEdGraphPinDirection Dir) -> UEdGraphPin*
			{
				for (UEdGraphPin* P : Node->Pins) { if (P->Direction == Dir && P->PinType.PinCategory == TEXT("struct") && P->PinType.PinSubCategoryObject.IsValid() && P->PinType.PinSubCategoryObject->GetName().Contains(TEXT("PoseLink"))) return P; }
				return nullptr;
			};

			const int32 X = Root->NodePosX, Y = Root->NodePosY + 260;
			FGraphNodeCreator<UAnimGraphNode_LocalToComponentSpace> C1(*G); UAnimGraphNode_LocalToComponentSpace* L2C = C1.CreateNode(); L2C->NodePosX = X - 1100; L2C->NodePosY = Y; C1.Finalize();
			FGraphNodeCreator<UAnimGraphNode_ModifyBone> C2(*G); UAnimGraphNode_ModifyBone* MB = C2.CreateNode();
			MB->Node.BoneToModify.BoneName = FName(TEXT("j_shoulder_le"));
			MB->Node.TranslationMode = BMM_Ignore; MB->Node.RotationMode = BMM_Additive; MB->Node.RotationSpace = BCS_BoneSpace; MB->Node.ScaleMode = BMM_Ignore;
			MB->NodePosX = X - 850; MB->NodePosY = Y; C2.Finalize();
			FGraphNodeCreator<UAnimGraphNode_TwoBoneIK> C3(*G); UAnimGraphNode_TwoBoneIK* IK = C3.CreateNode();
			IK->Node.IKBone.BoneName = FName(TEXT("j_wrist_le"));
			IK->Node.EffectorLocationSpace = BCS_BoneSpace;
			IK->Node.EffectorTarget = FBoneSocketTarget(FName(TEXT("j_gun")));
			IK->Node.JointTargetLocationSpace = BCS_BoneSpace;
			IK->Node.JointTarget = FBoneSocketTarget(FName(TEXT("j_elbow_le")));
			IK->Node.bMaintainEffectorRelRot = true;
			IK->Node.Alpha = 0.f;
			IK->NodePosX = X - 550; IK->NodePosY = Y; C3.Finalize();
			FGraphNodeCreator<UAnimGraphNode_ComponentToLocalSpace> C4(*G); UAnimGraphNode_ComponentToLocalSpace* C2L = C4.CreateNode(); C2L->NodePosX = X - 250; C2L->NodePosY = Y; C4.Finalize();

			UEdGraphPin* L2CIn = PinOf(L2C, EGPD_Input); UEdGraphPin* L2COut = PinOf(L2C, EGPD_Output);
			UEdGraphPin* MBIn = PinOf(MB, EGPD_Input); UEdGraphPin* MBOut = PinOf(MB, EGPD_Output);
			UEdGraphPin* IKIn = PinOf(IK, EGPD_Input); UEdGraphPin* IKOut = PinOf(IK, EGPD_Output);
			UEdGraphPin* C2LIn = PinOf(C2L, EGPD_Input); UEdGraphPin* C2LOut = PinOf(C2L, EGPD_Output);
			if (!L2CIn || !L2COut || !MBIn || !MBOut || !IKIn || !IKOut || !C2LIn || !C2LOut)
			{
				UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] faltan pines (%d%d%d%d%d%d%d%d)"), !!L2CIn, !!L2COut, !!MBIn, !!MBOut, !!IKIn, !!IKOut, !!C2LIn, !!C2LOut); return;
			}
			Source->BreakLinkTo(RootIn);
			Source->MakeLinkTo(L2CIn);
			L2COut->MakeLinkTo(MBIn);
			MBOut->MakeLinkTo(IKIn);
			IKOut->MakeLinkTo(C2LIn);
			C2LOut->MakeLinkTo(RootIn);

			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(ABP);
			FKismetEditorUtilities::CompileBlueprint(ABP);
			UPackage* Pkg = ABP->GetOutermost();
			FSavePackageArgs SaveArgs; SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			const bool bOk = UPackage::SavePackage(Pkg, ABP, *FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension()), SaveArgs);
			UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] hombro + IK final agregados antes de Output Pose (fuente %s). Guardado=%d"), *Source->GetOwningNode()->GetNodeTitle(ENodeTitleType::ListView).ToString(), bOk);
			return;
		}
	}
	UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré Output Pose"));
}

static FAutoConsoleCommand GAddShoulderIKCommand(
	TEXT("cg_addShoulderIK"),
	TEXT("Agrega hombro izquierdo + IK final de la mano izquierda antes de Output Pose en ABP_Arms."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&AddShoulderIK));

// cg_addWristFix: después del IK final de la mano izquierda agrega un Modify Bone de j_wrist_le
// (reemplazo de rotación en espacio de componente, alpha 0 en el asset). El juego le pone la rotación que
// la muñeca tenía respecto del arma mirando a nivel, para que los dedos no se metan en el guardamanos.
static void AddWristFix(const TArray<FString>& Args)
{
	const FString Path = Args.Num() > 0 ? Args[0] : TEXT("/Game/_main/placeholder/anim/agent/ABP_Arms.ABP_Arms");
	UAnimBlueprint* ABP = LoadObject<UAnimBlueprint>(nullptr, *Path);
	if (!ABP) return;
	TArray<UEdGraph*> Graphs; ABP->GetAllGraphs(Graphs);
	for (UEdGraph* G : Graphs)
	{
		for (UEdGraphNode* N : G->Nodes)
		{
			if (const UAnimGraphNode_ModifyBone* MB = Cast<UAnimGraphNode_ModifyBone>(N))
			{
				if (MB->Node.BoneToModify.BoneName == FName(TEXT("j_wrist_le")) && MB->Node.Translation.Equals(FVector(0.0, 0.0, 0.123), 1e-4)) { UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] el ajuste de muñeca ya existe")); return; }
			}
		}
	}
	for (UEdGraph* G : Graphs)
	{
		for (UEdGraphNode* N : G->Nodes)
		{
			UAnimGraphNode_TwoBoneIK* IK = Cast<UAnimGraphNode_TwoBoneIK>(N);
			if (!IK || IK->Node.IKBone.BoneName != FName(TEXT("j_wrist_le")) || IK->Node.EffectorLocationSpace != BCS_BoneSpace) continue;
			UEdGraphPin* IKOut = nullptr;
			for (UEdGraphPin* P : IK->Pins) { if (P->Direction == EGPD_Output) IKOut = P; }
			if (!IKOut || IKOut->LinkedTo.Num() != 1) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] salida del IK final sin un solo link")); return; }
			UEdGraphPin* Dest = IKOut->LinkedTo[0];
			FGraphNodeCreator<UAnimGraphNode_ModifyBone> C(*G); UAnimGraphNode_ModifyBone* MB = C.CreateNode();
			MB->Node.BoneToModify.BoneName = FName(TEXT("j_wrist_le"));
			MB->Node.TranslationMode = BMM_Ignore; MB->Node.RotationMode = BMM_Replace; MB->Node.RotationSpace = BCS_ComponentSpace; MB->Node.ScaleMode = BMM_Ignore;
			MB->Node.Alpha = 0.f;
			MB->Node.Translation = FVector(0.0, 0.0, 0.123); // marca para reconocer este nodo en juego (la traslación se ignora)
			MB->NodePosX = IK->NodePosX + 150; MB->NodePosY = IK->NodePosY + 200; C.Finalize();
			UEdGraphPin* In = nullptr; UEdGraphPin* Out = nullptr;
			for (UEdGraphPin* P : MB->Pins) { if (P->Direction == EGPD_Input && P->PinName == TEXT("ComponentPose")) In = P; if (P->Direction == EGPD_Output) Out = P; }
			if (!In || !Out) return;
			IKOut->BreakLinkTo(Dest); IKOut->MakeLinkTo(In); Out->MakeLinkTo(Dest);
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(ABP);
			FKismetEditorUtilities::CompileBlueprint(ABP);
			UPackage* Pkg = ABP->GetOutermost();
			FSavePackageArgs SaveArgs; SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			const bool bOk = UPackage::SavePackage(Pkg, ABP, *FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension()), SaveArgs);
			UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] ajuste de muñeca agregado después del IK final. Guardado=%d"), bOk);
			return;
		}
	}
	UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré el IK final"));
}

static FAutoConsoleCommand GAddWristFixCommand(TEXT("cg_addWristFix"), TEXT("Agrega el ajuste de muñeca izquierda después del IK final en ABP_Arms."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&AddWristFix));

// cg_addGestureLayer: al final de ABP_Arms (antes de Output Pose, después del RefPoseConvert y del IK final) agrega
// Layered Blend per Bone: base = la pose de siempre; capa 0 = Sequence Evaluator (clip y tiempo del gesto, de
// UMW19WeaponAnimInstance) -> RefPoseConvert, solo desde j_clavicle_le (brazo izquierdo entero, dedos incluidos).
// El peso lo da GetGestureWeight (0 = sin efecto). Los gestos de IW (vm_gesture_*) traen el brazo izquierdo y el
// derecho/arma por separado (_rhand); el arma la mueve el Character con el tag_weapon del _rhand.
#include "AnimGraphNode_LayeredBoneBlend.h"
#include "AnimGraphNode_SequenceEvaluator.h"
#include "K2Node_CallFunction.h"
#include "MW19WeaponAnimInstance.h"

static void AddGestureLayer(const TArray<FString>& Args)
{
	const FString Path = Args.Num() > 0 ? Args[0] : TEXT("/Game/_main/placeholder/anim/agent/ABP_Arms.ABP_Arms");
	UAnimBlueprint* ABP = LoadObject<UAnimBlueprint>(nullptr, *Path);
	if (!ABP) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré %s"), *Path); return; }
	UClass* RPCClass = FindObject<UClass>(nullptr, TEXT("/Script/SeAnimModuleEditor.AnimGraphNode_RefPoseConvert"));
	if (!RPCClass) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré AnimGraphNode_RefPoseConvert")); return; }
	TArray<UEdGraph*> Graphs; ABP->GetAllGraphs(Graphs);
	for (UEdGraph* G : Graphs)
	{
		for (UEdGraphNode* N : G->Nodes)
		{
			const UAnimGraphNode_LayeredBoneBlend* LB = Cast<UAnimGraphNode_LayeredBoneBlend>(N);
			if (LB && LB->Node.LayerSetup.Num() > 0 && LB->Node.LayerSetup[0].BranchFilters.Num() > 0 && LB->Node.LayerSetup[0].BranchFilters[0].BoneName == FName(TEXT("j_clavicle_le")))
			{
				UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] la capa de gestos ya existe")); return;
			}
		}
	}
	auto FindPin = [](UEdGraphNode* Node, EEdGraphPinDirection Dir, const TCHAR* Name) -> UEdGraphPin*
	{
		for (UEdGraphPin* P : Node->Pins)
		{
			if (P->Direction != Dir) continue;
			if (Name && P->PinName != FName(Name)) continue;
			if (!Name && !(P->PinType.PinCategory == TEXT("struct") && P->PinType.PinSubCategoryObject.IsValid() && P->PinType.PinSubCategoryObject->GetName().Contains(TEXT("PoseLink")))) continue;
			return P;
		}
		return nullptr;
	};
	auto CallNode = [](UEdGraph* G, const TCHAR* Func, int32 X, int32 Y) -> UK2Node_CallFunction*
	{
		UFunction* F = UMW19WeaponAnimInstance::StaticClass()->FindFunctionByName(Func);
		if (!F) return nullptr;
		FGraphNodeCreator<UK2Node_CallFunction> C(*G); UK2Node_CallFunction* K = C.CreateNode();
		K->SetFromFunction(F); K->NodePosX = X; K->NodePosY = Y; C.Finalize();
		return K;
	};
	for (UEdGraph* G : Graphs)
	{
		if (G->GetFName() != FName(TEXT("AnimGraph"))) continue;
		for (UEdGraphNode* N : G->Nodes)
		{
			UAnimGraphNode_Root* Root = Cast<UAnimGraphNode_Root>(N);
			if (!Root) continue;
			UEdGraphPin* RootIn = nullptr;
			for (UEdGraphPin* P : Root->Pins) { if (P->Direction == EGPD_Input) RootIn = P; }
			if (!RootIn || RootIn->LinkedTo.Num() != 1) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] Output Pose sin un solo link")); return; }
			UEdGraphPin* Source = RootIn->LinkedTo[0];
			const int32 X = Root->NodePosX, Y = Root->NodePosY + 600;

			FGraphNodeCreator<UAnimGraphNode_SequenceEvaluator> CS(*G); UAnimGraphNode_SequenceEvaluator* SE = CS.CreateNode();
			SE->NodePosX = X - 900; SE->NodePosY = Y;
			CS.Finalize();
			for (FOptionalPinFromProperty& Opt : SE->ShowPinForProperties)
			{
				if (Opt.PropertyName == FName(TEXT("Sequence")) || Opt.PropertyName == FName(TEXT("ExplicitTime"))) Opt.bShowPin = true;
			}
			SE->ReconstructNode();

			UAnimGraphNode_Base* RPC = NewObject<UAnimGraphNode_Base>(G, RPCClass, NAME_None, RF_Transactional);
			G->AddNode(RPC, false, false); RPC->CreateNewGuid(); RPC->PostPlacedNewNode(); RPC->AllocateDefaultPins();
			RPC->NodePosX = X - 600; RPC->NodePosY = Y;

			FGraphNodeCreator<UAnimGraphNode_LayeredBoneBlend> CL(*G); UAnimGraphNode_LayeredBoneBlend* LB = CL.CreateNode();
			LB->NodePosX = X - 300; LB->NodePosY = Y - 200;
			CL.Finalize();
			if (LB->Node.BlendPoses.Num() == 0) LB->AddPinToBlendByFilter();
			if (LB->Node.LayerSetup.Num() == 0) LB->Node.LayerSetup.AddDefaulted();
			FBranchFilter Filter; Filter.BoneName = FName(TEXT("j_clavicle_le")); Filter.BlendDepth = 0;
			LB->Node.LayerSetup[0].BranchFilters = { Filter };
			LB->ReconstructNode();

			UK2Node_CallFunction* KClip = CallNode(G, TEXT("GetGestureLeftClip"), X - 1250, Y);
			UK2Node_CallFunction* KTime = CallNode(G, TEXT("GetGestureTime"), X - 1250, Y + 120);
			UK2Node_CallFunction* KWeight = CallNode(G, TEXT("GetGestureWeight"), X - 600, Y + 200);
			if (!KClip || !KTime || !KWeight) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré los getters del gesto")); return; }

			UEdGraphPin* SEOut = FindPin(SE, EGPD_Output, nullptr);
			UEdGraphPin* SESeq = FindPin(SE, EGPD_Input, TEXT("Sequence"));
			UEdGraphPin* SETime = FindPin(SE, EGPD_Input, TEXT("ExplicitTime"));
			UEdGraphPin* RPCIn = FindPin(RPC, EGPD_Input, nullptr);
			UEdGraphPin* RPCOut = FindPin(RPC, EGPD_Output, nullptr);
			UEdGraphPin* LBBase = FindPin(LB, EGPD_Input, TEXT("BasePose"));
			UEdGraphPin* LBLayer = FindPin(LB, EGPD_Input, TEXT("BlendPoses_0"));
			UEdGraphPin* LBWeight = FindPin(LB, EGPD_Input, TEXT("BlendWeights_0"));
			UEdGraphPin* LBOut = FindPin(LB, EGPD_Output, nullptr);
			if (!SEOut || !SESeq || !SETime || !RPCIn || !RPCOut || !LBBase || !LBLayer || !LBWeight || !LBOut)
			{
				UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] faltan pines (%d%d%d%d%d%d%d%d%d)"), !!SEOut, !!SESeq, !!SETime, !!RPCIn, !!RPCOut, !!LBBase, !!LBLayer, !!LBWeight, !!LBOut);
				for (UEdGraphPin* P : LB->Pins) UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] pin LB %s"), *P->PinName.ToString());
				for (UEdGraphPin* P : SE->Pins) UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] pin SE %s"), *P->PinName.ToString());
				return;
			}
			KClip->GetReturnValuePin()->MakeLinkTo(SESeq);
			KTime->GetReturnValuePin()->MakeLinkTo(SETime);
			KWeight->GetReturnValuePin()->MakeLinkTo(LBWeight);
			SEOut->MakeLinkTo(RPCIn);
			RPCOut->MakeLinkTo(LBLayer);
			Source->BreakLinkTo(RootIn);
			Source->MakeLinkTo(LBBase);
			LBOut->MakeLinkTo(RootIn);

			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(ABP);
			FKismetEditorUtilities::CompileBlueprint(ABP);
			UPackage* Pkg = ABP->GetOutermost();
			FSavePackageArgs SaveArgs; SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			const bool bOk = UPackage::SavePackage(Pkg, ABP, *FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension()), SaveArgs);
			UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] capa de gestos (j_clavicle_le) agregada antes de Output Pose. Estado=%d Guardado=%d"), (int32)ABP->Status, bOk);
			return;
		}
	}
	UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré Output Pose"));
}

static FAutoConsoleCommand GAddGestureLayerCommand(TEXT("cg_addGestureLayer"), TEXT("Agrega la capa por hueso del brazo izquierdo (gestos) al final de ABP_Arms."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&AddGestureLayer));

// cg_addActionInertia: agrega un nodo Dead Blending (mezcla inercial) justo antes de Output Pose de ABP_Arms.
// Las acciones del arma cambian de clip en seco (retracted -> drop, drop -> raise, reload, inspect...); el
// UMW19WeaponAnimInstance le pide una mezcla inercial a este nodo en cada cambio de acción (ver RequestActionInertia).
static void AddActionInertia(const TArray<FString>& Args)
{
	const FString Path = Args.Num() > 0 ? Args[0] : TEXT("/Game/_main/placeholder/anim/agent/ABP_Arms.ABP_Arms");
	UAnimBlueprint* ABP = LoadObject<UAnimBlueprint>(nullptr, *Path);
	if (!ABP) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré %s"), *Path); return; }
	UClass* DBClass = FindObject<UClass>(nullptr, TEXT("/Script/AnimGraph.AnimGraphNode_DeadBlending"));
	if (!DBClass) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré AnimGraphNode_DeadBlending")); return; }
	TArray<UEdGraph*> Graphs; ABP->GetAllGraphs(Graphs);
	for (UEdGraph* G : Graphs)
	{
		for (UEdGraphNode* N : G->Nodes)
		{
			if (N && N->IsA(DBClass)) { UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] el Dead Blending ya existe")); return; }
		}
	}
	for (UEdGraph* G : Graphs)
	{
		if (G->GetFName() != FName(TEXT("AnimGraph"))) continue;
		for (UEdGraphNode* N : G->Nodes)
		{
			UAnimGraphNode_Root* Root = Cast<UAnimGraphNode_Root>(N);
			if (!Root) continue;
			UEdGraphPin* RootIn = nullptr;
			for (UEdGraphPin* P : Root->Pins) { if (P->Direction == EGPD_Input) RootIn = P; }
			if (!RootIn || RootIn->LinkedTo.Num() != 1) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] Output Pose sin un solo link")); return; }
			UEdGraphPin* Source = RootIn->LinkedTo[0];

			UAnimGraphNode_Base* DB = NewObject<UAnimGraphNode_Base>(G, DBClass, NAME_None, RF_Transactional);
			G->AddNode(DB, false, false); DB->CreateNewGuid(); DB->PostPlacedNewNode(); DB->AllocateDefaultPins();
			DB->NodePosX = Root->NodePosX - 250; DB->NodePosY = Root->NodePosY + 250;
			UEdGraphPin* DBIn = nullptr; UEdGraphPin* DBOut = nullptr;
			for (UEdGraphPin* P : DB->Pins)
			{
				const bool bPose = P->PinType.PinCategory == TEXT("struct") && P->PinType.PinSubCategoryObject.IsValid() && P->PinType.PinSubCategoryObject->GetName().Contains(TEXT("PoseLink"));
				if (!bPose) continue;
				if (P->Direction == EGPD_Input && !DBIn) DBIn = P;
				if (P->Direction == EGPD_Output && !DBOut) DBOut = P;
			}
			if (!DBIn || !DBOut) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] Dead Blending sin pines de pose")); return; }
			Source->BreakLinkTo(RootIn);
			Source->MakeLinkTo(DBIn);
			DBOut->MakeLinkTo(RootIn);

			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(ABP);
			FKismetEditorUtilities::CompileBlueprint(ABP);
			UPackage* Pkg = ABP->GetOutermost();
			FSavePackageArgs SaveArgs; SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			const bool bOk = UPackage::SavePackage(Pkg, ABP, *FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension()), SaveArgs);
			UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] Dead Blending agregado antes de Output Pose. Estado=%d Guardado=%d"), (int32)ABP->Status, bOk);
			return;
		}
	}
	UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré Output Pose"));
}

static FAutoConsoleCommand GAddActionInertiaCommand(TEXT("cg_addActionInertia"), TEXT("Agrega un Dead Blending (mezcla inercial entre acciones) antes de Output Pose en ABP_Arms."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&AddActionInertia));

// ---------------- Transiciones del ABP de brazos (dump y pulido) ----------------
#include "AnimStateTransitionNode.h"
#include "AnimStateNodeBase.h"
#include "AnimGraphNode_SequencePlayer.h"
#include "AnimGraphNode_BlendListBase.h"

// Propiedad dentro del struct "Node" de un nodo del AnimGraph (FAnimNode_*), por nombre.
static bool MW19SetNodeProp(UObject* GraphNode, const TCHAR* PropName, const TCHAR* Value, FString* OutOld = nullptr)
{
	FStructProperty* NodeProp = CastField<FStructProperty>(GraphNode->GetClass()->FindPropertyByName(TEXT("Node")));
	if (!NodeProp) return false;
	void* NodePtr = NodeProp->ContainerPtrToValuePtr<void>(GraphNode);
	FProperty* P = NodeProp->Struct->FindPropertyByName(PropName);
	if (!P) return false;
	void* VP = P->ContainerPtrToValuePtr<void>(NodePtr);
	if (OutOld) { OutOld->Reset(); P->ExportTextItem_Direct(*OutOld, VP, nullptr, nullptr, PPF_None); }
	if (Value) return P->ImportText_Direct(Value, VP, nullptr, PPF_None) != nullptr;
	return true;
}

static void DumpABP(const TArray<FString>& Args)
{
	const FString Path = Args.Num() > 0 ? Args[0] : TEXT("/Game/_main/placeholder/anim/agent/ABP_Arms.ABP_Arms");
	UAnimBlueprint* ABP = LoadObject<UAnimBlueprint>(nullptr, *Path);
	if (!ABP) { UE_LOG(LogKeeper, Error, TEXT("[ABPDUMP] no encontré %s"), *Path); return; }
	TArray<UEdGraph*> Graphs; ABP->GetAllGraphs(Graphs);
	for (UEdGraph* G : Graphs)
	{
		for (UEdGraphNode* N : G->Nodes)
		{
			if (!N) continue;
			if (UAnimStateTransitionNode* T = Cast<UAnimStateTransitionNode>(N))
			{
				UE_LOG(LogKeeper, Display, TEXT("[ABPDUMP] %s TRANSICION %s -> %s logica=%d dur=%.2f modo=%d"), *G->GetName(),
					T->GetPreviousState() ? *T->GetPreviousState()->GetStateName() : TEXT("?"), T->GetNextState() ? *T->GetNextState()->GetStateName() : TEXT("?"),
					(int32)T->LogicType, T->CrossfadeDuration, (int32)T->BlendMode);
				continue;
			}
			FString Extra;
			if (UAnimGraphNode_SequencePlayer* SP = Cast<UAnimGraphNode_SequencePlayer>(N))
			{
				FString Seq, Grp; MW19SetNodeProp(SP, TEXT("Sequence"), nullptr, &Seq); MW19SetNodeProp(SP, TEXT("GroupName"), nullptr, &Grp);
				Extra = FString::Printf(TEXT(" seq=%s grupo=%s"), *Seq, *Grp);
			}
			if (N->IsA(UAnimGraphNode_BlendListBase::StaticClass()))
			{
				FString TT, BT, Times; MW19SetNodeProp(N, TEXT("TransitionType"), nullptr, &TT); MW19SetNodeProp(N, TEXT("BlendType"), nullptr, &BT); MW19SetNodeProp(N, TEXT("BlendTime"), nullptr, &Times);
				Extra = FString::Printf(TEXT(" transicion=%s curva=%s tiempos=%s"), *TT, *BT, *Times);
			}
			if (N->IsA(UAnimGraphNode_Base::StaticClass()))
			{
				UE_LOG(LogKeeper, Display, TEXT("[ABPDUMP] %s %s '%s'%s"), *G->GetName(), *N->GetClass()->GetName(), *N->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Extra);
			}
		}
	}
}
static FAutoConsoleCommand GDumpABPCommand(TEXT("cg_dumpABP"), TEXT("Lista nodos, transiciones y mezclas de ABP_Arms en el log ([ABPDUMP])."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&DumpABP));

// El nodo MDA suma en orden (Base x Poses_0 x Poses_1) y el orden importa: el ciclo de caminar, trotar y correr de IW está hecho sobre
// el reposo YA corrido por su offset. Los estados lo tenían al revés (el ciclo antes que el offset); medido en los clips, con el orden
// de IW la mano izquierda deja de despegarse del arma al correr (vaivén en la M4 3,1 -> 1,8 cm) y el arma sube y baja la mitad.
// cg_abpLoopOnOffset [mirar]: en los estados de ABP_Arms el offset (PoseR) pasa a la primera capa y el ciclo (PoseL) a la segunda.
static void AbpLoopOnOffset(const TArray<FString>& Args)
{
	const bool bLook = Args.Num() > 0 && Args[0] == TEXT("mirar");
	UAnimBlueprint* ABP = LoadObject<UAnimBlueprint>(nullptr, TEXT("/Game/_main/placeholder/anim/agent/ABP_Arms.ABP_Arms"));
	if (!ABP) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré ABP_Arms")); return; }
	// Campo del triplete (Base, PoseL, PoseR...) que alimenta al reproductor conectado a este pin de pose.
	auto LayerOf = [](const UEdGraphPin* PosePin) -> FString
	{
		if (PosePin->LinkedTo.Num() != 1) return TEXT("-");
		for (const UEdGraphPin* P : PosePin->LinkedTo[0]->GetOwningNode()->Pins)
		{
			if (P->Direction == EGPD_Input && P->PinName == TEXT("Sequence") && P->LinkedTo.Num() == 1) return P->LinkedTo[0]->PinName.ToString();
		}
		return TEXT("?");
	};
	int32 Swapped = 0;
	TArray<UEdGraph*> Graphs; ABP->GetAllGraphs(Graphs);
	for (UEdGraph* G : Graphs)
	{
		const FString Name = G->GetName();
		const bool bLoopState = Name == TEXT("Walk") || Name == TEXT("Jog") || Name == TEXT("Sprint") || Name == TEXT("SuperSprint");
		for (UEdGraphNode* N : G->Nodes)
		{
			if (!N || N->GetClass()->GetName() != TEXT("AnimGraphNode_MDA")) continue;
			UEdGraphPin* P0 = N->FindPin(TEXT("Poses_0")); UEdGraphPin* P1 = N->FindPin(TEXT("Poses_1"));
			if (!P0 || !P1) continue;
			UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] %s %s: %s, %s"), *Name, *N->GetName(), *LayerOf(P0), *LayerOf(P1));
			if (bLook || !bLoopState || LayerOf(P0) != TEXT("PoseL") || LayerOf(P1) != TEXT("PoseR")) continue;
			UEdGraphPin* L = P0->LinkedTo[0]; UEdGraphPin* R = P1->LinkedTo[0];
			P0->BreakAllPinLinks(); P1->BreakAllPinLinks();
			R->MakeLinkTo(P0); L->MakeLinkTo(P1);
			++Swapped;
			UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT]   queda: %s, %s"), *LayerOf(P0), *LayerOf(P1));
		}
	}
	if (Swapped == 0) { UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] nada que cambiar")); return; }
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(ABP);
	FKismetEditorUtilities::CompileBlueprint(ABP);
	UPackage* Pkg = ABP->GetOutermost();
	FSavePackageArgs SaveArgs; SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bOk = UPackage::SavePackage(Pkg, ABP, *FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension()), SaveArgs);
	UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] %d estados cambiados. Estado=%d Guardado=%d"), Swapped, (int32)ABP->Status, bOk);
}
static FAutoConsoleCommand GAbpLoopOnOffsetCommand(TEXT("cg_abpLoopOnOffset"), TEXT("Orden de las capas de caminar, trotar y correr en ABP_Arms: el ciclo sobre el offset. cg_abpLoopOnOffset [mirar]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&AbpLoopOnOffset));

// cg_abpBlendPolish: todas las transiciones de la máquina de estados pasan a Inercialización (las resuelve el Dead
// Blending del final del ABP) con curva Hermite (ease-in/out) y tiempo por contexto; los Blend List también.
static void AbpBlendPolish(const TArray<FString>& Args)
{
	const FString Path = TEXT("/Game/_main/placeholder/anim/agent/ABP_Arms.ABP_Arms");
	UAnimBlueprint* ABP = LoadObject<UAnimBlueprint>(nullptr, *Path);
	if (!ABP) { UE_LOG(LogKeeper, Error, TEXT("[ABPEDIT] no encontré %s"), *Path); return; }
	const float Fast = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 0.15f;
	const float Long = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.25f;
	int32 NT = 0, NB = 0;
	TArray<UEdGraph*> Graphs; ABP->GetAllGraphs(Graphs);
	for (UEdGraph* G : Graphs)
	{
		for (UEdGraphNode* N : G->Nodes)
		{
			if (UAnimStateTransitionNode* T = Cast<UAnimStateTransitionNode>(N))
			{
				const FString From = T->GetPreviousState() ? T->GetPreviousState()->GetStateName() : FString();
				const FString To = T->GetNextState() ? T->GetNextState()->GetStateName() : FString();
				// Cambios de postura largos (entrar/salir de sprint, de agachado) más lentos; el resto, rápidos de combate.
				const bool bLong = (From + To).Contains(TEXT("sprint")) || (From + To).Contains(TEXT("crouch")) || (From + To).Contains(TEXT("prone"));
				T->Modify();
				T->LogicType = ETransitionLogicType::TLT_Inertialization;
				T->BlendMode = EAlphaBlendOption::HermiteCubic;
				T->CrossfadeDuration = bLong ? Long : Fast;
				++NT;
				UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] transición %s -> %s: inercialización %.2f s"), *From, *To, T->CrossfadeDuration);
			}
			else if (N && N->IsA(UAnimGraphNode_BlendListBase::StaticClass()))
			{
				N->Modify();
				const bool A = MW19SetNodeProp(N, TEXT("TransitionType"), TEXT("Inertialization"));
				const bool B = MW19SetNodeProp(N, TEXT("BlendType"), TEXT("HermiteCubic"));
				NB += (A || B) ? 1 : 0;
				UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] %s: inercialización=%d curva=%d"), *N->GetNodeTitle(ENodeTitleType::ListView).ToString(), A, B);
			}
		}
	}
	FBlueprintEditorUtils::MarkBlueprintAsModified(ABP);
	FKismetEditorUtilities::CompileBlueprint(ABP);
	UPackage* Pkg = ABP->GetOutermost();
	FSavePackageArgs SaveArgs; SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bOk = UPackage::SavePackage(Pkg, ABP, *FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension()), SaveArgs);
	UE_LOG(LogKeeper, Display, TEXT("[ABPEDIT] %d transiciones y %d blend lists pulidos. Estado=%d Guardado=%d"), NT, NB, (int32)ABP->Status, bOk);
}
static FAutoConsoleCommand GAbpBlendPolishCommand(TEXT("cg_abpBlendPolish"), TEXT("Transiciones de ABP_Arms a inercialización con curva ease y tiempos por contexto. cg_abpBlendPolish [rápido=0.15] [largo=0.25]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&AbpBlendPolish));

// ---------------- Esqueleto y hitboxes del cuerpo de tercera persona ----------------
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "AnimationRuntime.h"
#include "HAL/PlatformFileManager.h"

// cg_dumpSkel <malla>: lista los huesos (índice, padre, posición en espacio de componente de la referencia) y los cuerpos
// del Physics Asset en el log ([SKEL]).
static void DumpSkel(const TArray<FString>& Args)
{
	USkeletalMesh* Mesh = Args.Num() > 0 ? LoadObject<USkeletalMesh>(nullptr, *Args[0]) : nullptr;
	if (!Mesh) { UE_LOG(LogKeeper, Error, TEXT("[SKEL] no encontré la malla")); return; }
	const FReferenceSkeleton& R = Mesh->GetRefSkeleton();
	TArray<FTransform> CS;
	FAnimationRuntime::FillUpComponentSpaceTransforms(R, R.GetRefBonePose(), CS);
	for (int32 i = 0; i < R.GetNum(); ++i)
	{
		const int32 P = R.GetParentIndex(i);
		UE_LOG(LogKeeper, Display, TEXT("[SKEL] %3d %-28s padre=%-24s cs=(%.1f %.1f %.1f) local=(%.1f %.1f %.1f)"), i, *R.GetBoneName(i).ToString(),
			P >= 0 ? *R.GetBoneName(P).ToString() : TEXT("-"), CS[i].GetLocation().X, CS[i].GetLocation().Y, CS[i].GetLocation().Z,
			R.GetRefBonePose()[i].GetLocation().X, R.GetRefBonePose()[i].GetLocation().Y, R.GetRefBonePose()[i].GetLocation().Z);
	}
	if (UPhysicsAsset* PA = Mesh->GetPhysicsAsset())
	{
		for (USkeletalBodySetup* BS : PA->SkeletalBodySetups)
		{
			if (!BS) continue;
			UE_LOG(LogKeeper, Display, TEXT("[SKEL] cuerpo %-24s esferas=%d capsulas=%d cajas=%d convexos=%d"), *BS->BoneName.ToString(),
				BS->AggGeom.SphereElems.Num(), BS->AggGeom.SphylElems.Num(), BS->AggGeom.BoxElems.Num(), BS->AggGeom.ConvexElems.Num());
		}
	}
}
static FAutoConsoleCommand GDumpSkelCommand(TEXT("cg_dumpSkel"), TEXT("Lista huesos y cuerpos de física de una malla: cg_dumpSkel <malla>"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&DumpSkel));

// cg_addHitBodies <malla>: agrega al Physics Asset de la malla los cuerpos de impacto que falten: j_head (esfera arriba de la
// cabeza), j_neck (cápsula cuello -> cabeza) y j_ankle_le/ri (cápsula tobillo -> j_ball). Las medidas salen de la pose de
// referencia (cm, agente de IW). Guarda el Physics Asset.
static void AddHitBodies(const TArray<FString>& Args)
{
	USkeletalMesh* Mesh = Args.Num() > 0 ? LoadObject<USkeletalMesh>(nullptr, *Args[0]) : nullptr;
	UPhysicsAsset* PA = Mesh ? Mesh->GetPhysicsAsset() : nullptr;
	if (!PA) { UE_LOG(LogKeeper, Error, TEXT("[HITBOX] sin malla o sin Physics Asset")); return; }
	const FReferenceSkeleton& R = Mesh->GetRefSkeleton();
	TArray<FTransform> CS;
	FAnimationRuntime::FillUpComponentSpaceTransforms(R, R.GetRefBonePose(), CS);

	auto Has = [PA](FName Bone) { return PA->FindBodyIndex(Bone) != INDEX_NONE; };
	auto NewBody = [PA](FName Bone) -> USkeletalBodySetup*
	{
		USkeletalBodySetup* BS = NewObject<USkeletalBodySetup>(PA, NAME_None, RF_Transactional);
		BS->BoneName = Bone;
		// Default (no Kinematic): en un ragdoll (dummy abatido) estos cuerpos tienen que simular con el resto.
		BS->PhysicsType = PhysType_Default;
		BS->CollisionReponse = EBodyCollisionResponse::BodyCollision_Enabled;
		PA->SkeletalBodySetups.Add(BS);
		return BS;
	};
	// Cápsula del hueso A hacia el punto B (espacio de componente), en el espacio local de A.
	auto AddCapsule = [&](FName Bone, const FVector& ToCS, float Radius) -> bool
	{
		const int32 I = R.FindBoneIndex(Bone);
		if (I == INDEX_NONE || Has(Bone)) return false;
		const FVector A = FVector::ZeroVector;
		const FVector B = CS[I].InverseTransformPosition(ToCS);
		const FVector Axis = (B - A).GetSafeNormal();
		const float Len = FMath::Max(float((B - A).Size()) - 2.f * Radius, 1.f);
		FKSphylElem E(Radius, Len);
		E.Center = (A + B) * 0.5f;
		E.Rotation = FRotationMatrix::MakeFromZ(Axis).Rotator();
		NewBody(Bone)->AggGeom.SphylElems.Add(E);
		UE_LOG(LogKeeper, Display, TEXT("[HITBOX] %s: capsula r=%.1f largo=%.1f centro=%s"), *Bone.ToString(), Radius, Len, *E.Center.ToCompactString());
		return true;
	};
	int32 Added = 0;
	const int32 Head = R.FindBoneIndex(TEXT("j_head"));
	if (Head != INDEX_NONE && !Has(TEXT("j_head")))
	{
		// Esfera de la cabeza: el hueso j_head está en la base del cráneo; el centro va ~9 cm más arriba (+Z de la referencia de pie).
		FKSphereElem S(11.5f);
		S.Center = CS[Head].InverseTransformPosition(CS[Head].GetLocation() + FVector(0, 0, 9.f));
		NewBody(TEXT("j_head"))->AggGeom.SphereElems.Add(S);
		UE_LOG(LogKeeper, Display, TEXT("[HITBOX] j_head: esfera r=11.5 centro=%s"), *S.Center.ToCompactString());
		++Added;
	}
	if (Head != INDEX_NONE) Added += AddCapsule(TEXT("j_neck"), CS[Head].GetLocation(), 6.5f);
	for (const TCHAR* Side : { TEXT("le"), TEXT("ri") })
	{
		const int32 Ball = R.FindBoneIndex(*FString::Printf(TEXT("j_ball_%s"), Side));
		if (Ball != INDEX_NONE) Added += AddCapsule(*FString::Printf(TEXT("j_ankle_%s"), Side), CS[Ball].GetLocation(), 5.5f);
	}
	// Las balas trazan "complex" (para pegar en la malla exacta del mundo). Un cuerpo del Physics Asset solo tiene formas
	// simples: con el flag por defecto una traza complex lo atraviesa. Simple-as-complex = las cápsulas cuentan para las dos.
	int32 Flagged = 0;
	for (USkeletalBodySetup* BS : PA->SkeletalBodySetups)
	{
		if (BS && BS->CollisionTraceFlag != CTF_UseSimpleAsComplex)
		{
			BS->CollisionTraceFlag = CTF_UseSimpleAsComplex;
			++Flagged;
		}
	}
	UE_LOG(LogKeeper, Display, TEXT("[HITBOX] %d cuerpos pasados a simple-as-complex"), Flagged);
	PA->UpdateBodySetupIndexMap();

	// Uniones para el ragdoll: todo cuerpo (menos la raíz) tiene que colgar de una restricción hacia el cuerpo del ancestro más
	// cercano. Sin esto, al soltar el ragdoll la cabeza y el cuello que agregamos caen sueltos.
	TSet<FName> Constrained;
	for (const UPhysicsConstraintTemplate* CT : PA->ConstraintSetup)
	{
		if (CT) Constrained.Add(CT->DefaultInstance.ConstraintBone1);
	}
	int32 Joints = 0;
	for (USkeletalBodySetup* BS : PA->SkeletalBodySetups)
	{
		if (!BS || Constrained.Contains(BS->BoneName)) continue;
		const int32 Child = R.FindBoneIndex(BS->BoneName);
		int32 Parent = Child != INDEX_NONE ? R.GetParentIndex(Child) : INDEX_NONE;
		while (Parent != INDEX_NONE && !Has(R.GetBoneName(Parent))) Parent = R.GetParentIndex(Parent);
		if (Parent == INDEX_NONE) continue; // cuerpo raíz
		if (BS->PhysicsType == PhysType_Kinematic) BS->PhysicsType = PhysType_Default;
		UPhysicsConstraintTemplate* CT = NewObject<UPhysicsConstraintTemplate>(PA, NAME_None, RF_Transactional);
		FConstraintInstance& CI = CT->DefaultInstance;
		CI.JointName = BS->BoneName;
		CI.ConstraintBone1 = BS->BoneName;            // hijo
		CI.ConstraintBone2 = R.GetBoneName(Parent);   // padre
		CI.SetRefFrame(EConstraintFrame::Frame1, FTransform::Identity);
		CI.SetRefFrame(EConstraintFrame::Frame2, CS[Child].GetRelativeTransform(CS[Parent]));
		CI.SetLinearXMotion(ELinearConstraintMotion::LCM_Locked);
		CI.SetLinearYMotion(ELinearConstraintMotion::LCM_Locked);
		CI.SetLinearZMotion(ELinearConstraintMotion::LCM_Locked);
		const bool bHead = BS->BoneName == TEXT("j_head") || BS->BoneName == TEXT("j_neck");
		CI.SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Limited, bHead ? 35.f : 25.f);
		CI.SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Limited, bHead ? 35.f : 25.f);
		CI.SetAngularTwistLimit(EAngularConstraintMotion::ACM_Limited, bHead ? 30.f : 10.f);
		CT->SetDefaultProfile(CI);
		PA->ConstraintSetup.Add(CT);
		PA->DisableCollision(PA->FindBodyIndex(BS->BoneName), PA->FindBodyIndex(R.GetBoneName(Parent)));
		UE_LOG(LogKeeper, Display, TEXT("[HITBOX] restriccion %s -> %s"), *BS->BoneName.ToString(), *R.GetBoneName(Parent).ToString());
		++Joints;
	}
	UE_LOG(LogKeeper, Display, TEXT("[HITBOX] %d restricciones nuevas, %d en total"), Joints, PA->ConstraintSetup.Num());
	PA->UpdateBoundsBodiesArray();
	PA->InvalidateAllPhysicsMeshes();
	PA->MarkPackageDirty();
	UPackage* Pkg = PA->GetOutermost();
	const FString File = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
	FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*File, false); // los .uasset commiteados quedan de solo lectura (LFS lockable)
	FSavePackageArgs SaveArgs; SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bOk = UPackage::SavePackage(Pkg, PA, *File, SaveArgs);
	UE_LOG(LogKeeper, Display, TEXT("[HITBOX] %s: %d cuerpos agregados, %d en total. Guardado=%d"), *PA->GetName(), Added, PA->SkeletalBodySetups.Num(), bOk);
}
static FAutoConsoleCommand GAddHitBodiesCommand(TEXT("cg_addHitBodies"), TEXT("Agrega j_head, j_neck y tobillos al Physics Asset de una malla: cg_addHitBodies <malla>"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&AddHitBodies));

// cg_tuneRagdoll <malla>: calibra el Physics Asset para un ragdoll con peso (no "plastilina"):
//   - Masa por segmento (~80 kg en total, proporciones de un adulto) y amortiguación lineal/angular baja: la caída la manda la
//     gravedad, no el aire espeso.
//   - Límites anatómicos por articulación. Codos y rodillas son bisagras: el eje sale de la referencia (codo: plano brazo /
//     antebrazo; rodilla: el pie va hacia atrás) y el marco de la restricción se gira al centro del rango, así el límite
//     simétrico de Swing1 cubre 0..145° hacia un solo lado. Cadera: flexión -15..110°.
//   - Fricción articular: drive de velocidad angular (SLERP) con objetivo 0, que frena el movimiento relativo entre huesos
//     sin frenar la caída del cuerpo entero. Proyección activada (sin estiramientos) y sin colisión entre vecinos.
// Guarda el Physics Asset.
static void TuneRagdoll(const TArray<FString>& Args)
{
	USkeletalMesh* Mesh = Args.Num() > 0 ? LoadObject<USkeletalMesh>(nullptr, *Args[0]) : nullptr;
	UPhysicsAsset* PA = Mesh ? Mesh->GetPhysicsAsset() : nullptr;
	if (!PA) { UE_LOG(LogKeeper, Error, TEXT("[RAGDOLL] sin malla o sin Physics Asset")); return; }
	const FReferenceSkeleton& R = Mesh->GetRefSkeleton();
	TArray<FTransform> CS;
	FAnimationRuntime::FillUpComponentSpaceTransforms(R, R.GetRefBonePose(), CS);
	auto CSOf = [&](const TCHAR* N) { const int32 I = R.FindBoneIndex(N); return I != INDEX_NONE ? CS[I] : FTransform::Identity; };

	// --- Masa y amortiguación por cuerpo ---
	struct FMass { const TCHAR* Prefix; float Kg; };
	static const FMass Masses[] = {
		{ TEXT("j_mainroot"), 11.f }, { TEXT("j_proc_spinelower"), 8.f }, { TEXT("j_proc_spine4"), 8.f }, { TEXT("j_proc_spineupperlift"), 9.f },
		{ TEXT("j_spine4"), 10.f }, { TEXT("j_neck"), 1.5f }, { TEXT("j_head"), 5.f }, { TEXT("j_shoulder"), 2.2f }, { TEXT("j_elbow"), 1.4f },
		{ TEXT("j_wrist"), 0.5f }, { TEXT("j_hiptwist"), 2.f }, { TEXT("j_hip"), 7.f }, { TEXT("j_knee"), 3.5f }, { TEXT("j_ankle"), 1.f } };
	float Total = 0.f;
	for (USkeletalBodySetup* BS : PA->SkeletalBodySetups)
	{
		if (!BS) continue;
		const FString N = BS->BoneName.ToString();
		float Kg = 3.f;
		for (const FMass& M : Masses) { if (N.StartsWith(M.Prefix)) { Kg = M.Kg; break; } }
		BS->DefaultInstance.bOverrideMass = true;
		BS->DefaultInstance.SetMassOverride(Kg, true);
		BS->DefaultInstance.LinearDamping = 0.05f;
		BS->DefaultInstance.AngularDamping = 0.35f;
		// Un cuerpo que arranca metido en el piso (cuerpo a tierra) sale despacio, no disparado.
		BS->DefaultInstance.SetOverrideMaxDepenetrationVelocity(true);
		BS->DefaultInstance.SetMaxDepenetrationVelocity(80.f);
		if (BS->PhysicsType == PhysType_Kinematic) BS->PhysicsType = PhysType_Default;
		Total += Kg;
	}

	// --- Articulaciones ---
	const FVector Fwd(1.f, 0.f, 0.f), Down(0.f, 0.f, -1.f);
	int32 Tuned = 0;
	for (UPhysicsConstraintTemplate* CT : PA->ConstraintSetup)
	{
		if (!CT) continue;
		FConstraintInstance& CI = CT->DefaultInstance;
		const FName ChildName = CI.ConstraintBone1, ParentName = CI.ConstraintBone2;
		const int32 C = R.FindBoneIndex(ChildName), P = R.FindBoneIndex(ParentName);
		if (C == INDEX_NONE || P == INDEX_NONE) continue;
		const FString N = ChildName.ToString();
		const FTransform ChildRel = CS[C].GetRelativeTransform(CS[P]);
		const bool bLeft = N.EndsWith(TEXT("_le"));
		const TCHAR* Sfx = bLeft ? TEXT("le") : TEXT("ri");

		// Bisagra: eje (espacio de componente) y rango [Lo, Hi] respecto de la referencia.
		bool bHinge = false;
		FVector AxisCS = FVector::ZeroVector;
		float Lo = 0.f, Hi = 0.f, Swing2 = 5.f, Twist = 10.f, S1 = 20.f, S2 = 20.f, Friction = 3.f;
		if (N.StartsWith(TEXT("j_elbow")))
		{
			const FVector Sh = CSOf(*FString::Printf(TEXT("j_shoulder_%s"), Sfx)).GetLocation(), El = CS[C].GetLocation();
			const FVector Wr = CSOf(*FString::Printf(TEXT("j_wrist_%s"), Sfx)).GetLocation();
			const FVector Upper = (El - Sh).GetSafeNormal(), Fore = (Wr - El).GetSafeNormal();
			AxisCS = FVector::CrossProduct(Fore, -Upper).GetSafeNormal();
			const float RefBend = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Upper, Fore), -1.f, 1.f)));
			bHinge = !AxisCS.IsNearlyZero();
			Lo = -RefBend - 3.f; Hi = 145.f - RefBend; Swing2 = 4.f; Twist = 15.f; Friction = 1.5f;
		}
		else if (N.StartsWith(TEXT("j_knee")))
		{
			AxisCS = FVector::CrossProduct(Down, -Fwd); // el pie va hacia atrás
			bHinge = true; Lo = -3.f; Hi = 145.f; Swing2 = 3.f; Twist = 5.f;
		}
		else if (N.StartsWith(TEXT("j_hiptwist")))
		{
			S1 = S2 = 3.f; Twist = 25.f;
		}
		else if (N.StartsWith(TEXT("j_hip")))
		{
			AxisCS = FVector::CrossProduct(Down, Fwd); // flexión: el muslo va hacia adelante
			bHinge = true; Lo = -15.f; Hi = 110.f; Swing2 = 40.f; Twist = 30.f;
		}
		else if (N.StartsWith(TEXT("j_ankle"))) { S1 = 35.f; S2 = 25.f; Twist = 20.f; Friction = 2.f; }
		// La muñeca de IW lleva la pronación (giro del antebrazo) en el twist.
		else if (N.StartsWith(TEXT("j_wrist"))) { S1 = 55.f; S2 = 35.f; Twist = 60.f; Friction = 1.f; }
		else if (N.StartsWith(TEXT("j_shoulder"))) { S1 = 85.f; S2 = 80.f; Twist = 75.f; Friction = 1.5f; }
		else if (N == TEXT("j_head")) { S1 = 30.f; S2 = 30.f; Twist = 35.f; Friction = 2.f; }
		else if (N == TEXT("j_neck")) { S1 = 35.f; S2 = 35.f; Twist = 30.f; Friction = 2.f; }
		else
		{
			// Columna: si la restricción salta un nivel (hueso intermedio sin cuerpo) se le da más rango.
			const bool bSkip = R.GetParentIndex(C) != P && R.GetParentIndex(R.GetParentIndex(C)) != P;
			S1 = S2 = bSkip ? 30.f : 22.f; Twist = bSkip ? 25.f : 15.f; Friction = 4.f;
		}

		FQuat Q = FQuat::Identity;
		float Center = 0.f;
		if (bHinge)
		{
			const FVector AxisLocal = CS[C].InverseTransformVectorNoScale(AxisCS).GetSafeNormal();
			Q = FRotationMatrix::MakeFromXZ(FVector::ForwardVector, AxisLocal).ToQuat(); // X = hueso, Z = eje de la bisagra
			Center = (Lo + Hi) * 0.5f;
			S1 = (Hi - Lo) * 0.5f;
			S2 = Swing2;
			const FQuat Rb(Q.RotateVector(FVector::UpVector), FMath::DegreesToRadians(Center));
			CI.SetRefFrame(EConstraintFrame::Frame1, FTransform(Q, FVector::ZeroVector));
			CI.SetRefFrame(EConstraintFrame::Frame2, FTransform(ChildRel.GetRotation() * Rb * Q, ChildRel.GetLocation()));
		}
		else
		{
			CI.SetRefFrame(EConstraintFrame::Frame1, FTransform::Identity);
			CI.SetRefFrame(EConstraintFrame::Frame2, ChildRel);
		}
		CI.SetLinearXMotion(ELinearConstraintMotion::LCM_Locked);
		CI.SetLinearYMotion(ELinearConstraintMotion::LCM_Locked);
		CI.SetLinearZMotion(ELinearConstraintMotion::LCM_Locked);
		CI.SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Limited, S1);
		CI.SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Limited, S2);
		CI.SetAngularTwistLimit(EAngularConstraintMotion::ACM_Limited, Twist);
		CI.ProfileInstance.ConeLimit.bSoftConstraint = false;
		CI.ProfileInstance.TwistLimit.bSoftConstraint = false;
		CI.SetDisableCollision(true);
		CI.SetProjectionParams(true, 0.8f, 0.8f, 1.f, 10.f);
		// Fricción articular (frena el movimiento relativo, no la caída del cuerpo).
		CI.SetAngularDriveMode(EAngularDriveMode::SLERP);
		CI.SetAngularVelocityDriveSLERP(true);
		CI.SetOrientationDriveTwistAndSwing(false, false);
		CI.SetOrientationDriveSLERP(false);
		CI.SetAngularVelocityTarget(FVector::ZeroVector);
		CI.SetAngularDriveParams(0.f, Friction, 0.f);
		CT->SetDefaultProfile(CI);
		PA->DisableCollision(PA->FindBodyIndex(ChildName), PA->FindBodyIndex(ParentName));
		UE_LOG(LogKeeper, Display, TEXT("[RAGDOLL] %-22s -> %-22s %s swing %.0f/%.0f twist %.0f%s friccion %.1f"), *N, *ParentName.ToString(),
			bHinge ? TEXT("bisagra") : TEXT("cono   "), S1, S2, Twist, bHinge ? *FString::Printf(TEXT(" (centro %.0f, rango %.0f..%.0f)"), Center, Lo, Hi) : TEXT(""), Friction);
		++Tuned;
	}
	// Sin colisión entre cuerpos del mismo ragdoll: los brazos debajo del pecho (cuerpo a tierra, arma en las manos) se
	// repelían con el torso y lanzaban el cuerpo un metro. Los límites de las articulaciones ya impiden las poses imposibles.
	int32 Pairs = 0;
	for (int32 i = 0; i < PA->SkeletalBodySetups.Num(); ++i)
	{
		for (int32 j = i + 1; j < PA->SkeletalBodySetups.Num(); ++j) { PA->DisableCollision(i, j); ++Pairs; }
	}
	PA->UpdateBoundsBodiesArray();
	PA->InvalidateAllPhysicsMeshes();
	PA->MarkPackageDirty();
	UPackage* Pkg = PA->GetOutermost();
	const FString File = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
	FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*File, false);
	FSavePackageArgs SaveArgs; SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bOk = UPackage::SavePackage(Pkg, PA, *File, SaveArgs);
	UE_LOG(LogKeeper, Display, TEXT("[RAGDOLL] %s: %d cuerpos (%.1f kg), %d articulaciones calibradas, %d pares sin colisión. Guardado=%d"), *PA->GetName(),
		PA->SkeletalBodySetups.Num(), Total, Tuned, Pairs, bOk);
}
static FAutoConsoleCommand GTuneRagdollCommand(TEXT("cg_tuneRagdoll"), TEXT("Masa, amortiguación y límites anatómicos del ragdoll en el Physics Asset de una malla: cg_tuneRagdoll <malla>"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&TuneRagdoll));

// cg_fitTorsoBack <malla> [margen=1.5] [huesos...]: "mochila invisible". Las cápsulas del torso se generaron por hueso y por
// detrás sobresalen de la espalda: tirado boca arriba el cuerpo queda apoyado en ellas, flotando. Para cada cuerpo del torso
// (j_spine4, j_proc_spineupperlift, j_proc_spinelower por defecto) se busca la piel de la espalda (vértices de la malla en pose de
// referencia dentro de la altura y el ancho de la cápsula, el más de atrás = -X) y la cápsula se achica por detrás hasta quedar
// "margen" cm adentro de la piel: el radio baja D/2 y el centro avanza D/2 (el frente queda donde estaba). Guarda el asset.
static void FitTorsoBack(const TArray<FString>& Args)
{
	USkeletalMesh* Mesh = Args.Num() > 0 ? LoadObject<USkeletalMesh>(nullptr, *Args[0]) : nullptr;
	UPhysicsAsset* PA = Mesh ? Mesh->GetPhysicsAsset() : nullptr;
	const FSkeletalMeshModel* Model = Mesh ? Mesh->GetImportedModel() : nullptr;
	if (!PA || !Model || Model->LODModels.Num() == 0) { UE_LOG(LogKeeper, Error, TEXT("[TORSO] sin malla, Physics Asset o modelo importado")); return; }
	const float Margin = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 1.5f;
	TArray<FName> Bones;
	for (int32 i = 2; i < Args.Num(); ++i) Bones.Add(FName(*Args[i]));
	if (Bones.Num() == 0) Bones = { TEXT("j_spine4"), TEXT("j_proc_spineupperlift"), TEXT("j_proc_spinelower") };
	const FReferenceSkeleton& R = Mesh->GetRefSkeleton();
	TArray<FTransform> CS;
	FAnimationRuntime::FillUpComponentSpaceTransforms(R, R.GetRefBonePose(), CS);
	TArray<FVector> Verts;
	for (const FSkelMeshSection& Sec : Model->LODModels[0].Sections)
	{
		for (const FSoftSkinVertex& V : Sec.SoftVertices) Verts.Add(FVector(V.Position));
	}
	// Suela de referencia (para [FEET]): el vértice más bajo de cada pie respecto del tobillo y de la bola en la pose de referencia.
	for (const TCHAR* Sfx : { TEXT("le"), TEXT("ri") })
	{
		const int32 A = R.FindBoneIndex(*FString::Printf(TEXT("j_ankle_%s"), Sfx));
		const int32 Bb = R.FindBoneIndex(*FString::Printf(TEXT("j_ball_%s"), Sfx));
		if (A == INDEX_NONE || Bb == INDEX_NONE) continue;
		const FVector AP = CS[A].GetLocation(), BP = CS[Bb].GetLocation();
		float Low = TNumericLimits<float>::Max();
		for (const FVector& V : Verts)
		{
			if (FVector::Dist2D(V, AP) < 18.f && V.Z < AP.Z + 5.f) Low = FMath::Min(Low, (float)V.Z);
		}
		UE_LOG(LogKeeper, Display, TEXT("[TORSO] pie %s: tobillo z=%.2f bola z=%.2f suela (vértice más bajo) z=%.2f -> tobillo %.2f y bola %.2f sobre la suela"),
			Sfx, AP.Z, BP.Z, Low, AP.Z - Low, BP.Z - Low);
	}
	int32 Changed = 0;
	for (const FName& Bone : Bones)
	{
		const int32 BI = PA->FindBodyIndex(Bone);
		const int32 RI = R.FindBoneIndex(Bone);
		if (BI == INDEX_NONE || RI == INDEX_NONE) { UE_LOG(LogKeeper, Warning, TEXT("[TORSO] %s: sin cuerpo"), *Bone.ToString()); continue; }
		USkeletalBodySetup* BS = PA->SkeletalBodySetups[BI];
		for (FKSphylElem& E : BS->AggGeom.SphylElems)
		{
			const FTransform ElemCS = E.GetTransform() * CS[RI];
			const FVector C = ElemCS.GetLocation();
			const FVector Axis = ElemCS.GetRotation().GetAxisZ();
			const float HalfLen = E.Length * 0.5f;
			// Extensión de la cápsula en cada eje del componente.
			const FVector Ext(E.Radius + FMath::Abs(Axis.X) * HalfLen, E.Radius + FMath::Abs(Axis.Y) * HalfLen, E.Radius + FMath::Abs(Axis.Z) * HalfLen);
			const float Back = C.X - Ext.X;
			// Piel de la espalda: el vértice más de atrás dentro de la franja de la cápsula (altura completa, ancho del 70 % central).
			float Skin = TNumericLimits<float>::Max();
			int32 N = 0;
			for (const FVector& V : Verts)
			{
				if (FMath::Abs(V.Z - C.Z) > Ext.Z || FMath::Abs(V.Y - C.Y) > Ext.Y * 0.7f || V.X > C.X) continue;
				Skin = FMath::Min(Skin, (float)V.X);
				++N;
			}
			if (N == 0) { UE_LOG(LogKeeper, Warning, TEXT("[TORSO] %s: sin vértices detrás"), *Bone.ToString()); continue; }
			const float Want = Skin + Margin;
			const float D = Want - Back;   // > 0: sobresale por detrás
			UE_LOG(LogKeeper, Display, TEXT("[TORSO] %s: cápsula radio %.1f largo %.1f, atrás en x=%.1f, piel x=%.1f (%d vértices) -> sobresale %.1f cm"),
				*Bone.ToString(), E.Radius, E.Length, Back, Skin, N, Skin - Back);
			if (D <= 0.05f) continue;
			const float NewRadius = FMath::Max(E.Radius - D * 0.5f, 3.f);
			const float Shift = (E.Radius - NewRadius); // lo que se corrió el radio = lo que avanza el centro
			const FVector NewCCS = C + FVector(Shift, 0.f, 0.f);
			E.Center = CS[RI].InverseTransformPosition(NewCCS);
			E.Radius = NewRadius;
			UE_LOG(LogKeeper, Display, TEXT("[TORSO] %s: radio -> %.1f, centro +%.1f cm adelante; atrás ahora en x=%.1f (piel %.1f, margen %.1f)"),
				*Bone.ToString(), NewRadius, Shift, NewCCS.X - (NewRadius + FMath::Abs(Axis.X) * HalfLen), Skin, Margin);
			++Changed;
		}
	}
	PA->UpdateBoundsBodiesArray();
	PA->InvalidateAllPhysicsMeshes();
	PA->MarkPackageDirty();
	UPackage* Pkg = PA->GetOutermost();
	const FString File = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
	FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*File, false);
	FSavePackageArgs SaveArgs; SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bOk = Changed > 0 ? UPackage::SavePackage(Pkg, PA, *File, SaveArgs) : true;
	UE_LOG(LogKeeper, Display, TEXT("[TORSO] %s: %d cápsulas ajustadas. Guardado=%d"), *PA->GetName(), Changed, bOk);
}
static FAutoConsoleCommand GFitTorsoBackCommand(TEXT("cg_fitTorsoBack"), TEXT("Achica por detrás las cápsulas del torso hasta la piel de la espalda: cg_fitTorsoBack <malla> [margen=1.5] [huesos...]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&FitTorsoBack));

// cg_probeDeathDir: para cada clip de muerte importado, cuánto se mueve j_mainroot (respecto de tag_origin, ejes del clip: X
// adelante) entre el primer y el último cuadro. Sirve para confirmar la convención de dirección (_8 / _2) de los nombres.
static void ProbeDeathDir(const TArray<FString>& Args)
{
	const FString Folder = TEXT("/Game/_main/placeholder/anim/tp");
	for (const TCHAR* Name : { TEXT("sdr_mp_exposed_stand_death01_torso_med_8_center"), TEXT("sdr_mp_exposed_stand_death01_torso_med_2_center"),
		TEXT("sdr_mp_exposed_stand_death01_torso_med_4"), TEXT("sdr_mp_exposed_stand_death01_torso_med_6"), TEXT("sdr_mp_exposed_stand_death01_head_med_8"),
		TEXT("sdr_mp_exposed_stand_death01_head_med_2"), TEXT("sdr_mp_exposed_crouch_death01_torso_med_8_center"), TEXT("sdr_mp_exposed_crouch_death01_torso_med_2_center") })
	{
		UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *(Folder / Name + TEXT(".") + Name));
		USkeleton* Sk = Seq ? Seq->GetSkeleton() : nullptr;
		if (!Sk) { UE_LOG(LogKeeper, Display, TEXT("[DEATHDIR] %s: no está"), Name); continue; }
		const FReferenceSkeleton& R = Sk->GetReferenceSkeleton();
		auto CSAt = [&](const TCHAR* Bone, double T) -> FVector
		{
			FTransform Acc = FTransform::Identity;
			for (int32 I = R.FindBoneIndex(Bone); I != INDEX_NONE; I = R.GetParentIndex(I))
			{
				FTransform L; Seq->GetBoneTransform(L, FSkeletonPoseBoneIndex(I), T, true);
				Acc = Acc * L;
			}
			return Acc.GetLocation();
		};
		const double Len = Seq->GetPlayLength();
		const FVector A = CSAt(TEXT("j_mainroot"), 0.0), B = CSAt(TEXT("j_mainroot"), Len);
		const FVector H0 = CSAt(TEXT("j_head"), 0.0), H1 = CSAt(TEXT("j_head"), Len);
		const FVector O0 = CSAt(TEXT("tag_origin"), 0.0), O1 = CSAt(TEXT("tag_origin"), Len);
		UE_LOG(LogKeeper, Display, TEXT("[DEATHDIR] %-52s %.2f s cadera %s -> %s | cabeza %s -> %s | tag_origin %s -> %s"), Name, Len,
			*A.ToCompactString(), *B.ToCompactString(), *H0.ToCompactString(), *H1.ToCompactString(), *O0.ToCompactString(), *O1.ToCompactString());
	}
}
static FAutoConsoleCommand GProbeDeathDirCommand(TEXT("cg_probeDeathDir"), TEXT("Desplazamiento de cadera y cabeza en clips de muerte (convención de dirección)."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&ProbeDeathDir));

// cg_resampleAnims <carpeta_/Game> [hz=60] [prefijo=vm_]: re-muestrea los clips (recursivo) a hz con Catmull-Rom.
// Los xanims de IW vienen a 30 Hz y el motor los interpola lineal: a 60+ fps el arma avanza en tramos rectos de 2 cuadros
// (la velocidad cambia cada 2 cuadros, se ve como un micro-escalón). Las keys nuevas pasan EXACTAMENTE por las originales
// (Catmull-Rom interpola) y la duración no cambia; los intermedios siguen la curva en vez de la recta. Rotaciones: los 4
// componentes del cuaternión alineados al mismo hemisferio y normalizados (pasos chicos de 33 ms: igual a squad al 0,01°).
// Clips en bucle (primera key = última en todas las pistas) usan los vecinos del otro extremo para que el empalme sea suave.
// También sube el muestreo de compresión (PlatformTargetFrameRate) a hz: si no, ACL vuelve a muestrear a 30.
namespace
{
	template <typename T>
	T CatmullRom(const T& P0, const T& P1, const T& P2, const T& P3, float t)
	{
		const float t2 = t * t, t3 = t2 * t;
		return (P1 * 2.f + (P2 - P0) * t + (P0 * 2.f - P1 * 5.f + P2 * 4.f - P3) * t2 + (P1 * 3.f - P0 - P2 * 3.f + P3) * t3) * 0.5f;
	}
	FQuat4f CatmullRomQ(FQuat4f Q0, const FQuat4f& Q1, FQuat4f Q2, FQuat4f Q3, float t)
	{
		if ((Q0 | Q1) < 0.f) Q0 = -Q0;
		if ((Q2 | Q1) < 0.f) Q2 = -Q2;
		if ((Q3 | Q2) < 0.f) Q3 = -Q3;
		const FVector4f V = CatmullRom(FVector4f(Q0.X, Q0.Y, Q0.Z, Q0.W), FVector4f(Q1.X, Q1.Y, Q1.Z, Q1.W), FVector4f(Q2.X, Q2.Y, Q2.Z, Q2.W), FVector4f(Q3.X, Q3.Y, Q3.Z, Q3.W), t);
		FQuat4f R(V.X, V.Y, V.Z, V.W);
		R.Normalize();
		return R;
	}
}

static void ResampleAnims(const TArray<FString>& Args)
{
	if (Args.Num() < 1) { UE_LOG(LogKeeper, Display, TEXT("[RESAMPLE] uso: cg_resampleAnims <carpeta_/Game> [hz=60] [prefijo=vm_]")); return; }
	const FString Folder = Args[0];
	const int32 Hz = Args.Num() > 1 ? FMath::Max(FCString::Atoi(*Args[1]), 1) : 60;
	const FString Prefix = Args.Num() > 2 ? Args[2] : FString(TEXT("vm_"));
	IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	AR.ScanPathsSynchronous({ Folder }, true);
	TArray<FAssetData> Assets;
	AR.GetAssetsByPath(FName(*Folder), Assets, true);
	const FFrameRate NewRate(Hz, 1);
	FStructProperty* TargetProp = FindFProperty<FStructProperty>(UAnimSequence::StaticClass(), TEXT("PlatformTargetFrameRate"));
	int32 Done = 0, Skipped = 0;
	for (const FAssetData& AD : Assets)
	{
		if (AD.AssetClassPath != UAnimSequence::StaticClass()->GetClassPathName() || !AD.AssetName.ToString().StartsWith(Prefix)) continue;
		UAnimSequence* Seq = Cast<UAnimSequence>(AD.GetAsset());
		if (!Seq) continue;
		const IAnimationDataModel* Model = Seq->GetDataModel();
		const FFrameRate OldRate = Model->GetFrameRate();
		const int32 OldKeys = Model->GetNumberOfKeys();
		const double Len = Seq->GetPlayLength();
		// Solo factores enteros hacia arriba (30 -> 60): las keys viejas caen exactas en las nuevas.
		const double Ratio = NewRate.AsDecimal() / OldRate.AsDecimal();
		const int32 F = FMath::RoundToInt(Ratio);
		if (OldKeys < 3 || F < 2 || !FMath::IsNearlyEqual(Ratio, (double)F, 1e-6))
		{
			UE_LOG(LogKeeper, Display, TEXT("[RESAMPLE] %s: se deja (%.0f Hz, %d keys)"), *AD.AssetName.ToString(), OldRate.AsDecimal(), OldKeys);
			++Skipped;
			continue;
		}
		TArray<FName> Tracks;
		Model->GetBoneTrackNames(Tracks);
		TArray<TArray<FTransform>> Old;
		Old.SetNum(Tracks.Num());
		// Bucle = ciclo (idle, caminar, correr...) con la primera key igual a la última. Recargas, inspect o raise también empiezan y
		// terminan en la pose de reposo, pero no se repiten: ahí los extremos usan su propia tangente.
		const FString LName = AD.AssetName.ToString().ToLower();
		bool bLoop = false;
		for (const TCHAR* Kw : { TEXT("idle"), TEXT("walk"), TEXT("jog"), TEXT("sprint"), TEXT("run"), TEXT("crawl"), TEXT("loop"), TEXT("breath") })
		{
			if (LName.Contains(Kw)) { bLoop = true; break; }
		}
		if (LName.Contains(TEXT("_to_")) || LName.Contains(TEXT("non_loop"))) bLoop = false; // transiciones y la versión sin bucle
		for (int32 t = 0; t < Tracks.Num(); ++t)
		{
			Model->GetBoneTrackTransforms(Tracks[t], Old[t]);
			const TArray<FTransform>& K = Old[t];
			if (K.Num() != OldKeys) { bLoop = false; continue; }
			if (!K[0].GetTranslation().Equals(K.Last().GetTranslation(), 0.01) || FMath::Abs(K[0].GetRotation() | K.Last().GetRotation()) < 0.9999999
				|| !K[0].GetScale3D().Equals(K.Last().GetScale3D(), 1e-3)) bLoop = false;
		}
		const int32 NewKeys = (OldKeys - 1) * F + 1;
		IAnimationDataController& C = Seq->GetController();
		C.OpenBracket(FText::FromString(TEXT("Re-muestrear")), false);
		C.SetFrameRate(NewRate, false);
		double MaxErrCm = 0.0, MaxErrDeg = 0.0;
		for (int32 t = 0; t < Tracks.Num(); ++t)
		{
			const TArray<FTransform>& K = Old[t];
			if (K.Num() != OldKeys) continue;
			auto At = [&](int32 i) -> const FTransform&
			{
				if (i < 0) return bLoop ? K[FMath::Max(OldKeys - 1 + i, 0)] : K[0];
				if (i >= OldKeys) return bLoop ? K[FMath::Min(i - (OldKeys - 1), OldKeys - 1)] : K[OldKeys - 1];
				return K[i];
			};
			TArray<FVector3f> Pos; TArray<FQuat4f> Rot; TArray<FVector3f> Scl;
			Pos.Reserve(NewKeys); Rot.Reserve(NewKeys); Scl.Reserve(NewKeys);
			for (int32 n = 0; n < NewKeys; ++n)
			{
				const int32 i = n / F;
				const float a = float(n % F) / F;
				if (a == 0.f || i >= OldKeys - 1)
				{
					const FTransform& X = K[FMath::Min(i, OldKeys - 1)];
					Pos.Add(FVector3f(X.GetTranslation())); Rot.Add(FQuat4f(X.GetRotation())); Scl.Add(FVector3f(X.GetScale3D()));
					continue;
				}
				const FTransform &A0 = At(i - 1), &A1 = At(i), &A2 = At(i + 1), &A3 = At(i + 2);
				Pos.Add(CatmullRom(FVector3f(A0.GetTranslation()), FVector3f(A1.GetTranslation()), FVector3f(A2.GetTranslation()), FVector3f(A3.GetTranslation()), a));
				Rot.Add(CatmullRomQ(FQuat4f(A0.GetRotation()), FQuat4f(A1.GetRotation()), FQuat4f(A2.GetRotation()), FQuat4f(A3.GetRotation()), a));
				Scl.Add(CatmullRom(FVector3f(A0.GetScale3D()), FVector3f(A1.GetScale3D()), FVector3f(A2.GetScale3D()), FVector3f(A3.GetScale3D()), a));
			}
			C.SetBoneTrackKeys(Tracks[t], Pos, Rot, Scl, false);
			// Control: las keys originales quedan intactas (rotación: mayor diferencia de componente del cuaternión, sin acos que
			// amplifica el ruido de float a ~0,03°).
			for (int32 i = 0; i < OldKeys; ++i)
			{
				MaxErrCm = FMath::Max(MaxErrCm, (double)FVector::Dist(FVector(Pos[i * F]), K[i].GetTranslation()));
				const FQuat Q0 = K[i].GetRotation(), Q1(Rot[i * F]);
				const double S = (Q0 | Q1) < 0.0 ? -1.0 : 1.0;
				MaxErrDeg = FMath::Max(MaxErrDeg, FMath::Max(FMath::Max(FMath::Abs(Q0.X - S * Q1.X), FMath::Abs(Q0.Y - S * Q1.Y)), FMath::Max(FMath::Abs(Q0.Z - S * Q1.Z), FMath::Abs(Q0.W - S * Q1.W))));
			}
		}
		if (TargetProp)
		{
			TargetProp->ContainerPtrToValuePtr<FPerPlatformFrameRate>(Seq)->Default = NewRate;
		}
		C.CloseBracket(false);
		if (TargetProp)
		{
			FPropertyChangedEvent Ev(TargetProp, EPropertyChangeType::ValueSet);
			Seq->PostEditChangeProperty(Ev);
		}
		Seq->MarkPackageDirty();
		UPackage* Pkg = Seq->GetOutermost();
		FSavePackageArgs SaveArgs; SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		const bool bOk = UPackage::SavePackage(Pkg, Seq, *FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension()), SaveArgs);
		++Done;
		UE_LOG(LogKeeper, Display, TEXT("[RESAMPLE] %s: %.0f -> %.0f Hz, keys %d -> %d, largo %.4f -> %.4f s, muestreo %.0f Hz (%d keys), bucle %s, error en keys originales %.5f cm / quat %.2e, %s"),
			*AD.AssetName.ToString(), OldRate.AsDecimal(), NewRate.AsDecimal(), OldKeys, Seq->GetDataModel()->GetNumberOfKeys(), Len, Seq->GetPlayLength(),
			Seq->GetSamplingFrameRate().AsDecimal(), Seq->GetNumberOfSampledKeys(), bLoop ? TEXT("si") : TEXT("no"), MaxErrCm, MaxErrDeg, bOk ? TEXT("guardado") : TEXT("ERROR al guardar"));
	}
	UE_LOG(LogKeeper, Display, TEXT("[RESAMPLE] %s: %d re-muestreados, %d sin cambios"), *Folder, Done, Skipped);
}
static FAutoConsoleCommand GResampleAnimsCommand(TEXT("cg_resampleAnims"), TEXT("Re-muestrea clips a más Hz con Catmull-Rom: cg_resampleAnims <carpeta_/Game> [hz=60] [prefijo=vm_]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&ResampleAnims));

// cg_fixAnimTeleports <carpeta_/Game> [aplicar=0] [ocultarCm=45] [prefijo=vm_]: huesos que en IW saltan de un lugar a otro
// de un cuadro al siguiente (el cargador nuevo que aparece en el arma, el viejo que se va). Entre las dos keys el motor
// interpola y durante un cuadro el cargador cruza la pantalla por el medio de la mira. Se deja la key de salida y la
// intermedia con escala ~0 y la intermedia ya en el destino: la pieza desaparece y aparece, nunca cruza.
// Además, en los clips re-muestreados (cg_resampleAnims) Catmull-Rom se pasaba 1/16 del salto en las keys inventadas vecinas:
// con un salto de 155 cm el cargador subía 10 cm durante un cuadro y tapaba la mira. Esas keys pasan a ser el punto medio
// (en todo salto de más de 12 cm; ocultar, solo desde ocultarCm). Se puede correr dos veces: no cambia nada.
static void FixAnimTeleports(const TArray<FString>& Args)
{
	if (Args.Num() < 1) { UE_LOG(LogKeeper, Display, TEXT("[TELEPORT] uso: cg_fixAnimTeleports <carpeta_/Game> [aplicar=0] [ocultarCm=45] [prefijo=vm_]")); return; }
	const bool bApply = Args.Num() > 1 && FCString::Atoi(*Args[1]) != 0;
	const float HideJump = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 45.f;
	constexpr float MinJump = 12.f;
	const FString Prefix = Args.Num() > 3 ? Args[3] : FString(TEXT("vm_"));
	constexpr float Hidden = 0.001f;
	IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	AR.ScanPathsSynchronous({ Args[0] }, true);
	TArray<FAssetData> Assets;
	AR.GetAssetsByPath(FName(*Args[0]), Assets, true);
	int32 Clips = 0, Jumps = 0;
	for (const FAssetData& AD : Assets)
	{
		if (AD.AssetClassPath != UAnimSequence::StaticClass()->GetClassPathName() || !AD.AssetName.ToString().StartsWith(Prefix)) continue;
		UAnimSequence* Seq = Cast<UAnimSequence>(AD.GetAsset());
		if (!Seq) continue;
		const IAnimationDataModel* Model = Seq->GetDataModel();
		const float Hz = Model->GetFrameRate().AsDecimal();
		TArray<FName> Tracks;
		Model->GetBoneTrackNames(Tracks);
		bool bChanged = false;
		for (const FName& Track : Tracks)
		{
			TArray<FTransform> K;
			Model->GetBoneTrackTransforms(Track, K);
			const int32 N = K.Num();
			TArray<int32> At, Mid;
			const bool bResampled = FMath::IsNearlyEqual(Hz, 60.f, 0.1f) && N % 2 == 1; // las keys impares son inventadas
			// Salto en 2 keys (clips de 30 Hz re-muestreados a 60: la del medio es inventada), con el hueso casi quieto antes y después.
			for (int32 i = 0; i + 2 < N; ++i)
			{
				const float J = FVector::Dist(K[i].GetTranslation(), K[i + 2].GetTranslation());
				if (J < MinJump) continue;
				const float Before = i >= 2 ? FVector::Dist(K[i - 2].GetTranslation(), K[i].GetTranslation()) : 0.f;
				const float After = i + 4 < N ? FVector::Dist(K[i + 2].GetTranslation(), K[i + 4].GetTranslation()) : 0.f;
				if (FMath::Max(Before, After) > 0.3f * J) continue;
				for (const int32 m : { i - 1, i + 3 })
				{
					if (!bResampled || i % 2 != 0 || m < 1 || m + 1 >= N) continue;
					const float Over = FVector::Dist(K[m].GetTranslation(), (K[m - 1].GetTranslation() + K[m + 1].GetTranslation()) * 0.5);
					if (Over < 0.3f) continue;
					Mid.Add(m);
					UE_LOG(LogKeeper, Display, TEXT("[TELEPORT] %s %s t=%.3f s: la key se pasa %.1f cm"), *AD.AssetName.ToString(), *Track.ToString(), m / Hz, Over);
				}
				if (J < HideJump || K[i + 1].GetScale3D().GetMax() < 0.01) continue;
				At.Add(i);
				UE_LOG(LogKeeper, Display, TEXT("[TELEPORT] %s %s t=%.3f s: %.1f cm (antes %.1f, después %.1f)"), *AD.AssetName.ToString(), *Track.ToString(), i / Hz, J, Before, After);
			}
			Jumps += At.Num();
			if (!bApply || (At.Num() == 0 && Mid.Num() == 0)) continue;
			for (int32 m : Mid)
			{
				const FVector S = K[m].GetScale3D();
				K[m].Blend(K[m - 1], K[m + 1], 0.5f);
				K[m].SetScale3D(S);
			}
			for (int32 i : At)
			{
				K[i].SetScale3D(FVector(Hidden));
				K[i + 1] = K[i + 2];
				K[i + 1].SetScale3D(FVector(Hidden));
			}
			TArray<FVector3f> Pos; TArray<FQuat4f> Rot; TArray<FVector3f> Scl;
			for (const FTransform& X : K) { Pos.Add(FVector3f(X.GetTranslation())); Rot.Add(FQuat4f(X.GetRotation())); Scl.Add(FVector3f(X.GetScale3D())); }
			Seq->GetController().SetBoneTrackKeys(Track, Pos, Rot, Scl, false);
			bChanged = true;
		}
		if (bChanged)
		{
			++Clips;
			Seq->PostEditChange();
			Seq->MarkPackageDirty();
			UPackage* Pkg = Seq->GetOutermost();
			const FString File = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
			FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*File, false);
			FSavePackageArgs SaveArgs; SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
			UE_LOG(LogKeeper, Display, TEXT("[TELEPORT] %s: %s"), *AD.AssetName.ToString(), UPackage::SavePackage(Pkg, Seq, *File, SaveArgs) ? TEXT("guardado") : TEXT("ERROR al guardar"));
		}
	}
	UE_LOG(LogKeeper, Display, TEXT("[TELEPORT] %s: %d saltos, %d clips cambiados"), *Args[0], Jumps, Clips);
}
static FAutoConsoleCommand GFixAnimTeleportsCommand(TEXT("cg_fixAnimTeleports"), TEXT("Oculta las piezas que saltan de lugar en un clip: cg_fixAnimTeleports <carpeta_/Game> [aplicar=0] [ocultarCm=45] [prefijo=vm_]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&FixAnimTeleports));

// El importador .cast de IWToUE abre su ventana de opciones salvo que el motor diga que es una prueba automática (UFactory::IsAutomatedImport).
// Scripts/frontend/import_parts.py lo prende mientras importa; así van las opciones por defecto (esqueleto + materiales IW9).
static FAutoConsoleCommand GImportSilentCommand(TEXT("cg_importSilent"), TEXT("cg_importSilent <0|1>: importar .cast sin la ventana de opciones."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { GIsAutomationTesting = A.Num() > 0 && FCString::Atoi(*A[0]) != 0; }));

// cg_shareSkeleton <malla> <malla modelo>: la malla pasa a usar el esqueleto de la otra (le agrega los huesos propios que falten) y se guarda. El
// importador de .cast hace un esqueleto por malla, y el Animation Blueprint de los brazos solo corre en mallas de su mismo esqueleto.
static void ShareSkeleton(const TArray<FString>& A)
{
	USkeletalMesh* Mesh = A.Num() > 1 ? LoadObject<USkeletalMesh>(nullptr, *A[0]) : nullptr;
	USkeletalMesh* Model = A.Num() > 1 ? LoadObject<USkeletalMesh>(nullptr, *A[1]) : nullptr;
	USkeleton* Skel = Model ? Model->GetSkeleton() : nullptr;
	if (!Mesh || !Skel) { UE_LOG(LogKeeper, Error, TEXT("[SHARE] no encontré las mallas")); return; }
	const FReferenceSkeleton& R = Mesh->GetRefSkeleton();
	const FReferenceSkeleton& Q = Model->GetRefSkeleton();
	int32 Common = 0, Moved = 0;
	for (int32 i = 0; i < R.GetNum(); ++i)
	{
		const int32 k = Q.FindBoneIndex(R.GetBoneName(i));
		if (k == INDEX_NONE) continue;
		++Common;
		const FTransform& X = R.GetRefBonePose()[i];
		const FTransform& Y = Q.GetRefBonePose()[k];
		const double Cm = FVector::Dist(X.GetLocation(), Y.GetLocation()), Deg = FMath::RadiansToDegrees(X.GetRotation().AngularDistance(Y.GetRotation()));
		if (Cm > 0.3 || Deg > 1.0) { ++Moved; UE_LOG(LogKeeper, Display, TEXT("[SHARE]   %s: %.2f cm, %.1f grados"), *R.GetBoneName(i).ToString(), Cm, Deg); }
	}
	bool bOk = Mesh->GetSkeleton() == Skel;
	if (!bOk && Skel->MergeAllBonesToBoneTree(Mesh))
	{
		Mesh->Modify();
		Mesh->SetSkeleton(Skel);
		Mesh->PostEditChange();
		bOk = true;
		for (UObject* O : { static_cast<UObject*>(Mesh), static_cast<UObject*>(Skel) })
		{
			UPackage* P = O->GetPackage();
			P->MarkPackageDirty();
			const FString File = FPackageName::LongPackageNameToFilename(P->GetName(), FPackageName::GetAssetPackageExtension());
			FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*File, false);
			FSavePackageArgs Args;
			Args.TopLevelFlags = RF_Public | RF_Standalone;
			bOk &= UPackage::SavePackage(P, O, *File, Args);
		}
	}
	UE_LOG(LogKeeper, Display, TEXT("[SHARE] %s -> %s: %d huesos, %d en común, %d corridos, listo %d"), *Mesh->GetName(), *Skel->GetName(), R.GetNum(), Common, Moved, bOk);
}
static FAutoConsoleCommand GShareSkeletonCommand(TEXT("cg_shareSkeleton"), TEXT("cg_shareSkeleton <malla> <malla modelo>: usa el esqueleto de la otra malla."), FConsoleCommandWithArgsDelegate::CreateStatic(&ShareSkeleton));

#endif
