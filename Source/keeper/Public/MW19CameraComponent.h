// MW19CameraComponent.h
// Cámara con FOV dinámico por velocidad, transición de ADS (solo FOV; la alineación real de
// la mira la hacen los brazos, no la cámara), head bob sutil, y shake de recoil casi imperceptible.
#pragma once

#include "CoreMinimal.h"
#include "WeaponStats.h"
#include "Camera/CameraComponent.h"
#include "MW19CameraComponent.generated.h"

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class UMW19CameraComponent : public UCameraComponent
{
	GENERATED_BODY()

public:
	UMW19CameraComponent();

	// ---------------- FOV DEL MUNDO (estilo MW19) ----------------
	// El FOV del mundo sale de las variables de consola cg_fov y cg_fovScale (como en CoD):
	// FOV = cg_fov * cg_fovScale. Se cambian en juego con la consola (cg_fov 90) o fijas en
	// Config/DefaultEngine.ini, sección [ConsoleVariables]. Default de MW19: cg_fov 80, rango 60-120.
	// cg_fov es FOV HORIZONTAL medido en una pantalla de FOVReferenceAspect (16:9 en MW19). En
	// pantallas más anchas se abre a los costados sin achicar nada (Hor+), igual que en CoD.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|FOV")
	float FOVReferenceAspect = 16.f / 9.f;

	// Cuánto sube el FOV al esprintar (efecto de "velocidad"), MW19 usa un kick sutil, no exagerado
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|FOV")
	float SprintFOVAdd = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|FOV")
	float FOVInterpSpeed = 8.f;

	// ---------------- ADS ----------------
	// FOV del mundo en ADS por defecto (si el arma no trae el suyo en el Data Asset, ADSZoomFOV).
	// Es el valor "Independent" de MW19: el FOV que tendría el ADS con cg_fov 80. Con
	// cg_adsFovAffected 1 (opción "ADS Field of View: Affected") se escala con tu cg_fov
	// manteniendo el mismo aumento.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|ADS")
	float DefaultADSZoomFOV = 70.f;

	// Tiempo de transición a ADS — ajustado para que coincida EXACTO con la duración real de
	// tu animación vm_p04_ar_akilo_ads_up (11 frames a 30fps = 0.367s). Si en algún momento
	// reemplazás esa animación por una de distinta duración, actualizá este valor a mano
	// (frames / fps) para que el FOV/cámara no se desincronice de la pose final del arma.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|ADS")
	float ADSInTime = 0.367f;

	// Misma duración que ADSInTime — confirmaste que vm_p04_ar_akilo_ads_down dura lo mismo
	// que ads_up (0.367s, 11 frames a 30fps).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|ADS")
	float ADSOutTime = 0.367f;

	// ---------------- FIRST PERSON FOV (arma/brazos) ----------------
	// FOV FIJO, solo para los componentes marcados como FirstPersonPrimitiveType=FirstPerson
	// (el Receiver y las piezas traseras del arma — ver AMW19WeaponActor). NO cambia con el
	// ADS (a diferencia del FOV del mundo, arriba) — es constante en todo momento, dando el
	// efecto "la parte trasera del arma se ve más grande/presente" típico de CoD, sin que
	// varíe al apuntar.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|FirstPersonFOV")
	float FirstPersonFOV = 70.f;

	// FOV del arma/brazos al estar en ADS (como el "ADS viewmodel FOV" de CoD). Se interpola desde
	// FirstPersonFOV con el mismo ADSAlpha que el FOV del mundo. Más bajo = arma más grande y más
	// cerca de la cámara. 0 = no cambia (usa FirstPersonFOV también en ADS).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|FirstPersonFOV")
	float FirstPersonADSFOV = 0.f;

	// ---------------- FIRST PERSON SCALE (arma/brazos) ----------------
	// Escala aplicada a TODO lo marcado FirstPerson (FirstPersonScale de la cámara) — a
	// diferencia del FOV de arriba, esta SÍ blendea entre hip y ADS con el mismo ADSAlpha que
	// el FOV del mundo. Sirve para dar un empuje sutil de tamaño al entrar en ADS sin tocar
	// geometría ni romper la continuidad del mesh (es un solo valor global, no por hueso/pieza).
	// < 1 = el arma y los brazos se comprimen hacia la cámara (en pantalla se ven igual) y
	// ninguna pared los puede atravesar. Es el equivalente al viewmodel de CoD dibujado "pegado"
	// a la cámara. 1 = sin compresión (clipea con paredes).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|FirstPersonFOV", meta = (ClampMin = "0.01", ClampMax = "1"))
	float FirstPersonHipScale = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|FirstPersonFOV", meta = (ClampMin = "0.01", ClampMax = "1"))
	float FirstPersonADSScale = 0.1f;

	// Tiempos de ADS del arma equipada (segundos; 0 = usar ADSInTime/ADSOutTime de arriba).
	// InAirTime se usa mientras el personaje está en el aire.
	UFUNCTION(BlueprintCallable, Category = "MW19|ADS")
	// OutTime 0 = salir de ADS tarda lo mismo que entrar (GroundTime).
	void SetWeaponADSTimes(float GroundTime, float InAirTime, float OutTime = 0.f) { WeaponADSTime = GroundTime; WeaponADSInAirTime = InAirTime; WeaponADSOutTime = OutTime; }

	// FOV de arma+brazos en ADS del arma equipada (0 = usar FirstPersonADSFOV de la cámara).
	void SetWeaponADSViewmodelFOV(float InFOV) { WeaponADSViewmodelFOV = InFOV; }
	float WeaponADSViewmodelFOV = 0.f;
	void SetWeaponHipViewmodelFOV(float InFOV) { WeaponHipViewmodelFOV = InFOV; }
	float WeaponHipViewmodelFOV = 0.f;

	// FOV del mundo en ADS del arma equipada (valor "Independent"; 0 = DefaultADSZoomFOV).
	void SetWeaponADSZoomFOV(float InFOV) { WeaponADSZoomFOV = InFOV; }
	float WeaponADSZoomFOV = 0.f;

	// FOV del mundo en cadera según cg_fov * cg_fovScale (en grados, a FOVReferenceAspect).
	UFUNCTION(BlueprintPure, Category = "MW19|FOV")
	static float GetCgFovEffective();

	// Convierte un FOV horizontal medido a FOVReferenceAspect al FOV horizontal de la pantalla actual (Hor+).
	float ToCurrentAspect(float ReferenceHorizontalFOV) const;

	// Tiempo de ADS que se está usando ahora mismo (según arma y si está en el aire).
	UFUNCTION(BlueprintPure, Category = "MW19|ADS")
	float GetEffectiveADSTime(bool bIn) const;

	UFUNCTION(BlueprintCallable, Category = "MW19|ADS")
	void SetIsAiming(bool bNewIsAiming);

	UFUNCTION(BlueprintPure, Category = "MW19|ADS")
	bool IsAiming() const { return bIsAiming; }

	// 0 = hip fire, 1 = ADS completo. Expuesto para que el Character use la MISMA curva de
	// transición al blendear la posición/rotación de los brazos (así todo llega sincronizado).
	UFUNCTION(BlueprintPure, Category = "MW19|ADS")
	float GetADSAlpha() const { return ADSAlpha; }

	// FOV horizontal del mundo (a 16:9) con la mira del arma equipada puesta. El de cadera es GetCgFovEffective().
	float GetADSWorldFov() const;

	// ---------------- HEAD BOB ----------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HeadBob")
	bool bEnableHeadBob = true;

	// Amplitud vertical del bob al caminar (bien chico a propósito)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HeadBob")
	float WalkBobAmplitude = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HeadBob")
	float WalkBobFrequency = 1.8f;

	// El bob se reduce mucho al esprintar y prácticamente desaparece en ADS (igual que en el juego real)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HeadBob")
	float SprintBobMultiplier = 1.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|HeadBob")
	float ADSBobMultiplier = 0.15f;

	// ---------------- RECOIL SHAKE (casi imperceptible a propósito) ----------------
	// El recoil "real" lo muestra la animación del arma (ver AMW19WeaponActor::PlayFireMontage).
	// Esto es solo un cosquilleo mínimo de cámara para dar "punch" al disparo, NO mueve el aim.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|RecoilShake")
	float RecoilShakeScale = 0.12f;

	// Grados máximos absolutos que el shake puede llegar a mover la cámara, pase lo que pase
	// (un techo de seguridad para que ningún recoil de arma "rompa" esto y sacuda demasiado)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|RecoilShake")
	float RecoilShakeMaxDegrees = 0.35f;

	// Qué tan rápido decae el shake de vuelta a cero (más alto = shake más corto/seco)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MW19|RecoilShake")
	float RecoilShakeDecaySpeed = 18.f;

	// Llamar en cada disparo con el recoil "crudo" del WeaponComponent (en grados). Internamente
	// lo escala a algo casi invisible — no uses esto para mover el aim, es puramente visual.
	UFUNCTION(BlueprintCallable, Category = "MW19|RecoilShake")
	// RawVertical/RawHorizontal: recoil real del tiro (grados), al que se vincula el golpe de cámara (cg_shotShakeRecoilLink).
	void AddRecoilShake(float VerticalDegrees, float HorizontalDegrees, float RawVertical = 0.f, float RawHorizontal = 0.f);
	// Réplica del cerrojo (cg_boltCycleKick): Fraction del golpe de pitch/roll del último AddRecoilShake, DelaySec después.
	void QueueBoltKick(float Fraction, float DelaySec);

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool bIsAiming = false;
	float ADSAlpha = 0.f; // 0 = hip, 1 = full ADS
	float ADSAlphaVel = 0.f; // 1/s: velocidad actual del ADS (solo se rampa al invertir a mitad de camino)
	bool bADSReversing = false;
	float WeaponADSTime = 0.f;
	float WeaponADSInAirTime = 0.f;
	float WeaponADSOutTime = 0.f;

	float BobTimeAccum = 0.f;
	FVector CameraBaseRelativeLocation = FVector::ZeroVector;

	FVector2D ShotShakeAngle = FVector2D::ZeroVector; // (yaw, pitch) grados
	FVector2D ShotShakeVel = FVector2D::ZeroVector;
	FVector2D PendingCamShakeImpulse = FVector2D::ZeroVector; // filtro de ataque suave (35-45 ms)
	float ShotShakeRoll = 0.f;
	float ShotShakeRollVel = 0.f;
	float PendingCamRollImpulse = 0.f;
	float LastShotPitchVel = 0.f, LastShotRollVel = 0.f; // impulsos del último tiro (para la réplica del cerrojo)
	struct FBoltKick { float Delay; float PitchVel; float RollVel; };
	TArray<FBoltKick> PendingBoltKicks;
	float TurnRoll = 0.f, TurnRollVel = 0.f, PrevTurnYaw = 0.f;
	bool bHasPrevTurnYaw = false;
public:
	// Movimiento de cámara de las animaciones de postura de IW (tag_camera; lo pone el Character cada cuadro).
	FTransform StanceCamOffset = FTransform::Identity;
	FVector AppliedStanceCamLoc = FVector::ZeroVector;
	// Mantle (clip _rhand del viewmodel, lo pone el Character cada cuadro). Como en IW, la cámara es tag_view * tag_camera:
	// - MantleViewOffset (tag_view, la bajada de la cabeza) mueve el componente, y con él el viewmodel colgado de la cámara.
	// - MantleCamLocal (tag_camera respecto de tag_view: roll/pitch) se aplica solo a la vista (GetCameraView), así el
	//   viewmodel no gira con ella y en pantalla queda contra-girado, como en el clip.
	FVector MantleViewOffset = FVector::ZeroVector;
	// Head bob sincronizado con los pasos del arma (AMW19Character::UpdateWeaponBob, cg_headBobScale): sin suavizado.
	FVector HeadBobLoc = FVector::ZeroVector;
	FRotator HeadBobRot = FRotator::ZeroRotator;
	void SetHeadBob(const FVector& Loc, const FRotator& Rot) { HeadBobLoc = Loc; HeadBobRot = Rot; }
	FTransform MantleCamLocal = FTransform::Identity;
	// Lo mismo para las acciones de los brazos que traen cámara propia (golpes cuerpo a cuerpo, ver UpdateActionCamera).
	FTransform ActionCamLocal = FTransform::Identity;
	/** Temblor de una explosión, con los números de earthquake() de IW (0,45 y 0,7 s al lado de una granada). */
	void AddQuake(float Scale, float Duration);
	void ClearQuakes() { Quakes.Reset(); }
	/** Balanceo de aturdido (0..1), lo pone el Character cada cuadro. */
	float StunSway = 0.f;
	virtual void GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView) override;
	// Sensación de disparo del arma equipada (la pone el Character cada cuadro).
	FWeaponFeelStats Feel;
private:
	struct FQuake { float Scale, Duration, Time; FVector Seed; };
	TArray<FQuake, TInlineAllocator<4>> Quakes;
	float StunSwayTime = 0.f;
	FRotator StepQuakes(float DeltaTime);

	float GetCurrentSpeed2D() const;
};
