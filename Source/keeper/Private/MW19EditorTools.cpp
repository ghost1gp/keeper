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
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"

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
		BS->PhysicsType = PhysType_Kinematic;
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

#endif
