// MW19MapTools.cpp — herramientas de editor para los mapas importados (Scripts/map_import).
//
// cg_packInstances <mínimo>
//   Junta los props repetidos del nivel abierto: cada malla que aparece <mínimo> veces o más (con la misma colisión) pasa de tener un actor
//   por copia a un solo actor con las copias como instancias. Shipment trae 9535 props y 4600 son contenedores del horizonte: como actores
//   sueltos tardaban en cargar y pesaban en cada recorrido del mundo. La colisión, la malla y los materiales quedan iguales.
//
// cg_buildReflections
//   Hornea las capturas de reflexión del nivel abierto (Scripts/map_import/reflections.py las pone). Sin ellas, dentro de un galpón todo refleja
//   el cielo abierto y parece mojado. Necesita el editor con placa de video (no sirve con -nullrhi).
//
// cg_vertexColors <carpeta de .bin, dentro de Saved> </Game/Maps/<mapa>/Meshes>
//   Pasa a las mallas el color de vértice que layers.py sacó del .c2m (el OBJ no lo lleva): es lo que dice dónde va cada capa de mugre.

#include "CoreMinimal.h"

#if WITH_EDITOR
#include "keeper.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/ReflectionCaptureComponent.h"
#include "Engine/ReflectionCapture.h"
#include "Engine/MapBuildDataRegistry.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "ShaderCompiler.h"
#include "AssetCompilingManager.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Serialization/MemoryReader.h"

static void PackInstances(const TArray<FString>& Args)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World) { UE_LOG(LogKeeper, Error, TEXT("[PACK] no hay un nivel abierto")); return; }
	const int32 Min = Args.Num() > 0 ? FMath::Max(FCString::Atoi(*Args[0]), 2) : 8;

	TMap<TPair<UStaticMesh*, FName>, TArray<AStaticMeshActor*>> Groups;
	int32 Total = 0;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (!C || !C->GetStaticMesh() || C->OverrideMaterials.Num() > 0) continue;
		Groups.FindOrAdd({ C->GetStaticMesh(), C->GetCollisionProfileName() }).Add(*It);
		++Total;
	}
	int32 Packed = 0, Actors = 0;
	for (const auto& G : Groups)
	{
		if (G.Value.Num() < Min) continue;
		const UStaticMeshComponent* Model = G.Value[0]->GetStaticMeshComponent();
		FActorSpawnParameters SP;
		SP.ObjectFlags = RF_Transactional;
		AActor* A = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP);
		if (!A) continue;
		UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(A, TEXT("Instances"), RF_Transactional);
		I->SetMobility(EComponentMobility::Static);
		I->SetStaticMesh(G.Key.Key);
		I->SetCollisionProfileName(G.Key.Value);
		I->CanCharacterStepUpOn = Model->CanCharacterStepUpOn;
		A->SetRootComponent(I);
		A->AddInstanceComponent(I);
		I->RegisterComponent();
		TArray<FTransform> T;
		for (const AStaticMeshActor* S : G.Value) T.Add(S->GetStaticMeshComponent()->GetComponentTransform());
		I->AddInstances(T, false, true);
		A->SetActorLabel(FString::Printf(TEXT("%s_x%d"), *G.Key.Key->GetName(), T.Num()));
		A->SetFolderPath(TEXT("PropsInstanced"));
		for (AStaticMeshActor* S : G.Value) World->DestroyActor(S);
		Packed += T.Num();
		++Actors;
	}
	World->MarkPackageDirty();
	UE_LOG(LogKeeper, Display, TEXT("[PACK] %d actores de malla: %d copias quedaron en %d actores (mínimo %d)"), Total, Packed, Actors, Min);
}
static FAutoConsoleCommand GPackInstancesCommand(TEXT("cg_packInstances"), TEXT("cg_packInstances <mínimo>: junta los props repetidos del nivel abierto en instancias."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&PackInstances));

static FAutoConsoleCommand GBuildReflectionsCommand(TEXT("cg_buildReflections"), TEXT("Hornea las capturas de reflexión del nivel abierto en el editor."),
	FConsoleCommandDelegate::CreateLambda([]
	{
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (!World) { UE_LOG(LogKeeper, Error, TEXT("[REFL] no hay un nivel abierto")); return; }
		FAssetCompilingManager::Get().FinishAllCompilation();
		if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
		GEditor->BuildReflectionCaptures(World);
		// El editor no guarda solo el paquete <mapa>_BuiltData cuando es nuevo: se guarda acá.
		int32 N = 0, Ok = 0;
		UMapBuildDataRegistry* Data = World->PersistentLevel->MapBuildData;
		for (TActorIterator<AReflectionCapture> It(World); It; ++It)
		{
			++N;
			if (Data && It->GetCaptureComponent() && Data->GetReflectionCaptureBuildData(It->GetCaptureComponent()->MapBuildDataId)) ++Ok;
		}
		bool bSaved = false;
		if (Data)
		{
			UPackage* Pkg = Data->GetOutermost();
			Pkg->FullyLoad();		// si ya había un horneado viene cargado a medias y guardarlo así cierra el editor
			const FString File = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
			FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*File, false);
			FSavePackageArgs Args;
			Args.TopLevelFlags = RF_Standalone;
			bSaved = UPackage::SavePackage(Pkg, Data, *File, Args);
		}
		UE_LOG(LogKeeper, Display, TEXT("[REFL] %s: %d de %d capturas con datos, paquete %s guardado=%d"), *World->GetName(), Ok, N, Data ? *Data->GetOutermost()->GetName() : TEXT("ninguno"), bSaved);
	}));

/** Los .bin traen n, y n veces la posición (cm, ya en ejes de UE) y el color de 8 bits. Se empareja por posición: el importador reordena los vértices. */
static void ApplyVertexColors(const TArray<FString>& Args)
{
	if (Args.Num() < 2) { UE_LOG(LogKeeper, Error, TEXT("[COLOR] uso: cg_vertexColors <carpeta> </Game/Maps/<mapa>/Meshes>")); return; }
	TArray<FString> Files;
	const FString Dir = FPaths::ProjectSavedDir() / Args[0];	// relativa a Saved: la consola parte los argumentos en los espacios
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.bin")), true, false);
	int32 Done = 0, Verts = 0, Far = 0;
	float Worst = 0.f;
	for (const FString& File : Files)
	{
		const FString Path = Args[1] / FPaths::GetBaseFilename(File);
		TArray<uint8> Raw;
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		FMeshDescription* D = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		if (!D || !FFileHelper::LoadFileToArray(Raw, *(Dir / File))) { UE_LOG(LogKeeper, Warning, TEXT("[COLOR] sin malla: %s"), *Path); continue; }

		FMemoryReader Ar(Raw);
		uint32 N = 0;
		Ar << N;
		TArray<FVector3f> Pos; TArray<FColor> Col;
		TMultiMap<FIntVector, int32> Grid;		// celdas de 1 cm
		Pos.SetNum(N); Col.SetNum(N);
		auto Cell = [](const FVector3f& P) { return FIntVector(FMath::FloorToInt32(P.X), FMath::FloorToInt32(P.Y), FMath::FloorToInt32(P.Z)); };
		for (uint32 i = 0; i < N; ++i)
		{
			Ar << Pos[i];
			Ar << Col[i].R; Ar << Col[i].G; Ar << Col[i].B; Ar << Col[i].A;
			Grid.Add(Cell(Pos[i]), i);
		}

		FStaticMeshAttributes Attr(*D);
		Attr.Register(true);
		TVertexAttributesRef<FVector3f> P = Attr.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector4f> C = Attr.GetVertexInstanceColors();
		TArray<int32> Near;
		for (const FVertexID V : D->Vertices().GetElementIDs())
		{
			int32 Best = INDEX_NONE;
			float BestD = 1.f;		// más lejos que 1 cm no es el mismo vértice
			const FIntVector Base = Cell(P[V]);
			for (int32 k = 0; k < 27; ++k)
			{
				Near.Reset();
				Grid.MultiFind(Base + FIntVector(k % 3 - 1, k / 3 % 3 - 1, k / 9 - 1), Near);
				for (const int32 i : Near)
				{
					const float Dist = FVector3f::Distance(Pos[i], P[V]);
					if (Dist < BestD) { BestD = Dist; Best = i; }
				}
			}
			++Verts;
			if (Best == INDEX_NONE) { ++Far; continue; }
			Worst = FMath::Max(Worst, BestD);
			const FVector4f Value(FLinearColor::FromSRGBColor(Col[Best]));		// el motor lo vuelve a pasar a sRGB al armar la malla
			for (const FVertexInstanceID I : D->GetVertexVertexInstanceIDs(V)) C[I] = Value;
		}
		Mesh->Modify();
		Mesh->CommitMeshDescription(0);
		Mesh->Build(true);
		Mesh->PostEditChange();
		UPackage* Pkg = Mesh->GetOutermost();
		const FString Out = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
		FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*Out, false);
		FAssetCompilingManager::Get().FinishAllCompilation();
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		if (UPackage::SavePackage(Pkg, Mesh, *Out, SaveArgs)) ++Done;
	}
	UE_LOG(LogKeeper, Display, TEXT("[COLOR] %s: %d de %d mallas, %d vértices, %d sin pareja, distancia máxima %.3f cm"), *Args[1], Done, Files.Num(), Verts, Far, Worst);
}
static FAutoConsoleCommand GVertexColorsCommand(TEXT("cg_vertexColors"), TEXT("cg_vertexColors <carpeta de .bin, dentro de Saved> <carpeta de mallas>: pinta las mallas importadas con el color de vértice de IW."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&ApplyVertexColors));
#endif
