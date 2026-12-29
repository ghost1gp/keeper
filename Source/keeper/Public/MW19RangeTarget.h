// MW19RangeTarget.h — piezas vivas del campo de tiro.
// AMW19RailTarget: el blanco blindado de MWII (military_shooting_target_armor_01) en su carro. Va y viene por el riel que cruza la
// pista (en las capturas de Ghost el mismo blanco está a la izquierda en una y a la derecha en otra), lleva su foco encima, se
// sacude con cada impacto, se vuelca al agotar la vida y vuelve a pararse. Es un AMW19TargetDummy: vida, zonas y marcas de impacto
// salen del mismo código; acá cambia el cuerpo (dos mallas rígidas) y la zona se deduce del punto donde pegó la bala.
// AMW19SwingGate: portón de vaivén de la cabina; se abre al empujarlo y vuelve solo.
#pragma once

#include "CoreMinimal.h"
#include "MW19TargetDummy.h"
#include "MW19RangeTarget.generated.h"

class UStaticMeshComponent;
class USpotLightComponent;
class UAudioComponent;
class USoundAttenuation;

UCLASS()
class AMW19RailTarget : public AMW19TargetDummy
{
	GENERATED_BODY()

public:
	AMW19RailTarget();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19|Blanco")
	TObjectPtr<UStaticMeshComponent> Cart;
	// Bisagra a la altura de las rodillas: todo lo de arriba se sacude y se vuelca.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19|Blanco")
	TObjectPtr<USceneComponent> Hinge;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19|Blanco")
	TObjectPtr<UStaticMeshComponent> Figure;
	// Foco colgado del techo que lo sigue: el cono sobre la pared cuando pasa cerca.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19|Blanco")
	TObjectPtr<USpotLightComponent> Lamp;

	// Recorrido hacia cada lado del punto donde está puesto (cm), velocidad de crucero (cm/s) y pausa en las puntas (s). 0 = quieto.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Blanco")
	float RailHalf = 230.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Blanco")
	float RailSpeed = 95.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Blanco")
	float RailPause = 1.6f;
	// Dónde arranca, de -1 a 1.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|Blanco")
	float RailStart = 0.f;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;
	virtual FName BoneAt(const FHitResult& Hit) const override;
	virtual bool ShowsName() const override { return false; }

	// Pruebas: lo lleva a un punto del riel (-1..1) y lo deja quieto ahí.
	void Park(float Where);

protected:
	virtual void GoDown(const FVector& HitDir, const FVector& HitPoint, FName HitBone, EMW19DeathZone Zone, const FVector* Blast = nullptr) override;
	virtual void ResetDummy() override;

private:
	enum class ETilt : uint8 { Up, Falling, Down, Rising };
	ETilt Tilt = ETilt::Up;
	// Grados: vuelco hacia atrás y giro, cada uno con su resorte.
	float Pitch = 0.f, PitchVel = 0.f, Twist = 0.f, TwistVel = 0.f;
	float RiseTime = 0.f;
	int32 Bounces = 0;
	float RailPos = 0.f, RailVel = 0.f, RailWait = 0.f, RailDir = 1.f;
	bool bRolling = false;
	FVector Home = FVector::ZeroVector;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Roll;
	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> Attenuation;

	void TickRail(float Dt);
	void TickTilt(float Dt);
	void PlayAt(const TCHAR* Name, float Volume, float Pitch01 = 1.f);
	void SetRolling(bool bOn);
};

UCLASS()
class AMW19SwingGate : public AActor
{
	GENERATED_BODY()

public:
	AMW19SwingGate();

	// La malla tiene el origen en el pivote y la hoja a lo largo de X (para cualquiera de los dos lados).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MW19|Porton")
	TObjectPtr<UStaticMeshComponent> Leaf;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	float Angle = 0.f, Velocity = 0.f, Length = 100.f, Side = 1.f, Top = 110.f;
	bool bPushed = false;
	float InitialYaw = 0.f;
	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> Attenuation;
	void PlayAt(const TCHAR* Name, float Volume);
};
