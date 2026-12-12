#include "LBFramework.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ALBDevice::ALBDevice()
{
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DeviceMesh"));
    SetRootComponent(Mesh);
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Mesh->SetCanEverAffectNavigation(false);
}

void ALBDevice::SubmitSolved()
{
    for (TActorIterator<ALBDirector> It(GetWorld()); It; ++It) { It->OnPuzzleSolved(StableId); break; }
}

void ALBDevice::SetSolvedVisual(bool bSolved)
{
    if (UMaterialInstanceDynamic* MI = Mesh->CreateAndSetMaterialInstanceDynamic(0))
    {
        MI->SetVectorParameterValue(TEXT("Color"), bSolved ? FLinearColor(.1f,.7f,.4f) : FLinearColor(.5f,.25f,.08f));
    }
}

ALBDoor::ALBDoor()
{
    PrimaryActorTick.bCanEverTick = true;
    FrameRoot=CreateDefaultSubobject<USceneComponent>(TEXT("FrameRoot"));SetRootComponent(FrameRoot);
    Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));Hinge->SetupAttachment(FrameRoot);
    Leaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorLeaf")); Leaf->SetupAttachment(Hinge);
    Leaf->SetMobility(EComponentMobility::Movable);
    Leaf->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Leaf->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
    Leaf->SetStaticMesh(Cube.Object);
    Leaf->SetRelativeLocation(FVector(0,65,120)); Leaf->SetRelativeScale3D(FVector(.12f,1.3f,2.4f));
}

void ALBDoor::BeginPlay() { Super::BeginPlay(); ResetDoor(); }
void ALBDoor::SetOpen(bool bValue, bool bInstant)
{
    if (bValue && bLocked) return;
    const bool bChanged = bOpen != bValue;
    bOpen = bValue;
    // An open leaf cannot snag a capsule or obstruct the second doorway.
    Leaf->SetCollisionEnabled(bOpen ? ECollisionEnabled::QueryOnly : ECollisionEnabled::QueryAndPhysics);
    Leaf->SetCollisionResponseToAllChannels(bOpen ? ECR_Ignore : ECR_Block);
    Leaf->SetCollisionResponseToChannel(ECC_GameTraceChannel2,ECR_Block);
    if (bInstant) Hinge->SetRelativeRotation(FRotator(0,bOpen ? OpenAngle : 0,0));
    if (bChanged)
    {
        for (TActorIterator<ALBDirector> It(GetWorld()); It; ++It) { It->PlaySound(It->Settings->DoorSound,GetActorLocation()); break; }
    }
}
void ALBDoor::ResetDoor() { bLocked = false; SetOpen(bDefaultOpen,true); }
void ALBDoor::Use()
{
    for (TActorIterator<ALBDirector> It(GetWorld()); It; ++It)
    {
        if (bLocked) It->Notify(TEXT("방송실 비상 개방 장치와 연결되어 있다."));
        else if (!bExternal || !It->bExit) SetOpen(!bOpen);
        break;
    }
}
void ALBDoor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Hinge->SetRelativeRotation(FMath::RInterpTo(Hinge->GetRelativeRotation(),FRotator(0,bOpen ? OpenAngle : 0,0),DeltaSeconds,6.f));
}

ALBPlayer::ALBPlayer()
{
    PrimaryActorTick.bCanEverTick = true;
    GetFirstPersonCameraComponent()->SetupAttachment(GetCapsuleComponent());
    GetFirstPersonCameraComponent()->SetRelativeLocation(FVector(0,0,62));
    GetFirstPersonCameraComponent()->SetRelativeRotation(FRotator::ZeroRotator);
    GetFirstPersonCameraComponent()->bEnableFirstPersonFieldOfView = false;
    GetFirstPersonCameraComponent()->bEnableFirstPersonScale = false;
    GetFirstPersonMesh()->SetVisibility(false,true); GetMesh()->SetVisibility(false,true);
    GetCharacterMovement()->MaxWalkSpeed = 250.f;
    GetCharacterMovement()->bOrientRotationToMovement = false;
    GetCharacterMovement()->MaxStepHeight = 25;
    bUseControllerRotationYaw = true;
    Flashlight = CreateDefaultSubobject<USpotLightComponent>(TEXT("Flashlight"));
    Flashlight->SetupAttachment(GetFirstPersonCameraComponent());
    Flashlight->SetRelativeLocation(FVector(15,12,-10));
    // Keep unpowered classrooms readable with a brighter, wider player beam.
    Flashlight->SetIntensity(6000); Flashlight->SetAttenuationRadius(2200);
    Flashlight->SetInnerConeAngle(22); Flashlight->SetOuterConeAngle(40);
    Flashlight->SetLightColor(FLinearColor(.82f,.87f,1.f));
    Flashlight->SetCastShadows(true);
}
void ALBPlayer::BeginPlay()
{
    Super::BeginPlay();
    for (TActorIterator<ALBDirector> It(GetWorld()); It; ++It) { Director = *It; break; }
}
void ALBPlayer::SetupPlayerInputComponent(UInputComponent* Component)
{
    // Inherit the first-person template body/camera, with a dedicated horror input layer.
    Component->BindAxis(TEXT("LBForward"),this,&ALBPlayer::Forward);
    Component->BindAxis(TEXT("LBRight"),this,&ALBPlayer::Right);
    Component->BindAxisKey(EKeys::MouseX,this,&ALBPlayer::Turn);
    Component->BindAxisKey(EKeys::MouseY,this,&ALBPlayer::Look);
    Component->BindKey(EKeys::E,IE_Pressed,this,&ALBPlayer::InteractPressed);
    Component->BindKey(EKeys::E,IE_Released,this,&ALBPlayer::InteractReleased).bExecuteWhenPaused = true;
    Component->BindKey(EKeys::F,IE_Pressed,this,&ALBPlayer::ToggleFlashlight);
}
bool ALBPlayer::CanMove() const
{
    return Director && Director->IsGameplay() && Director->Menu.IsEmpty() && Director->Stage != ELBStage::Intro && Director->Stage != ELBStage::Ending && Director->Stage != ELBStage::Complete;
}
void ALBPlayer::Forward(float V) { if (CanMove()) AddMovementInput(GetActorForwardVector(),V); }
void ALBPlayer::Back(float V) { Forward(-V); }
void ALBPlayer::Right(float V) { if (CanMove()) AddMovementInput(GetActorRightVector(),V); }
void ALBPlayer::Left(float V) { Right(-V); }
void ALBPlayer::Turn(float V) { if (CanMove()) AddControllerYawInput(V * (Director->Preferences->Sensitivity / .16f)); }
void ALBPlayer::Look(float V) { if (CanMove()) AddControllerPitchInput(-V * (Director->Preferences->Sensitivity / .16f)); }
void ALBPlayer::ToggleFlashlight() { if (CanMove()) Flashlight->ToggleVisibility(); }
AActor* ALBPlayer::FocusedActor() const
{
    if (!GetWorld()) return nullptr;
    FVector Start = GetFirstPersonCameraComponent()->GetComponentLocation();
    FVector End = Start + GetFirstPersonCameraComponent()->GetForwardVector()*200.f;
    FHitResult Hit; FCollisionQueryParams Params(SCENE_QUERY_STAT(LBFocus),false,this);
    GetWorld()->LineTraceSingleByChannel(Hit,Start,End,ECC_GameTraceChannel2,Params);
    return Hit.GetActor();
}
void ALBPlayer::InteractPressed()
{
    bInteractHeld = true;
    if (Director && Director->Menu.IsEmpty() && Director->IsGameplay()) Director->Use(FocusedActor());
}
void ALBPlayer::InteractReleased()
{
    bInteractHeld = false;
    if (Director) Director->CancelExitUnlock();
}
void ALBPlayer::ResetTransient()
{
    Stamina = 1; SinceSprint = 10; bSprinting = false; bInteractHeld = false; bSprintExhausted=false; DevWalkRemaining=0;
    GetCharacterMovement()->StopMovementImmediately(); Flashlight->SetVisibility(true);
}
void ALBPlayer::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!Director) return;
    const ULBSettings* S = Director->Settings;
    const APlayerController* PC = Cast<APlayerController>(GetController());
    const bool bWantsSprint = PC && PC->IsInputKeyDown(EKeys::LeftShift);
    if(!bWantsSprint)bSprintExhausted=false;
    const bool bMoving = GetVelocity().SizeSquared2D()>100.f;
    bSprinting = CanMove() && bMoving && bWantsSprint && Stamina > .001f && !bSprintExhausted;
    GetCharacterMovement()->MaxWalkSpeed = bSprinting ? S->SprintSpeed : S->WalkSpeed;
    if (bSprinting) { Stamina=FMath::Max(0.f,Stamina-DeltaSeconds/S->SprintSeconds); SinceSprint=0;if(Stamina<=.001f)bSprintExhausted=true; }
    else { SinceSprint += DeltaSeconds; if (SinceSprint >= S->RecoveryDelay) Stamina=FMath::Min(1.f,Stamina+DeltaSeconds/S->RecoverySeconds); }
    StepTime -= DeltaSeconds;
#if !UE_BUILD_SHIPPING
    if(DevWalkRemaining>0&&CanMove()){Forward(1);DevWalkRemaining=FMath::Max(0.f,DevWalkRemaining-DeltaSeconds);}
#endif
    if (CanMove() && bMoving && StepTime <= 0 && GetCharacterMovement()->IsMovingOnGround())
    {
        StepTime = bSprinting ? .3f : .52f;
        Director->HandlePlayerStep();
    }
}

ALBEnemy::ALBEnemy()
{
    PrimaryActorTick.bCanEverTick = true;
    BodyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Body")); SetRootComponent(BodyRoot);
    GuardVisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("GuardVisualRoot")); GuardVisualRoot->SetupAttachment(BodyRoot);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> GuardMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    const FLinearColor Uniform(.025f,.045f,.060f), Pants(.035f,.045f,.052f), Black(.006f,.009f,.012f);
    const FLinearColor Skin(.24f,.255f,.23f), Brass(.38f,.27f,.10f), Reflective(.32f,.29f,.18f), Metal(.22f,.25f,.24f);
    const struct { const TCHAR* Name; FVector Position; FVector Scale; FLinearColor Color; uint8 Shape; FRotator Rotation; } Pieces[] = {
        {TEXT("Torso"),{0,0,120},{.34f,.58f,.72f},Uniform,0,FRotator::ZeroRotator},
        {TEXT("Neck"),{0,0,158},{.14f,.16f,.12f},Skin,1,FRotator::ZeroRotator},
        {TEXT("Head"),{0,0,178},{.30f,.31f,.34f},Skin,1,FRotator::ZeroRotator},
        {TEXT("FaceShadow"),{16,0,180},{.045f,.235f,.115f},Black,0,FRotator::ZeroRotator},
        {TEXT("CapCrown"),{0,0,199},{.31f,.34f,.12f},Uniform,0,FRotator::ZeroRotator},
        {TEXT("CapBrim"),{15,0,192},{.44f,.40f,.035f},Black,0,FRotator::ZeroRotator},
        {TEXT("LegL"),{0,-17,44},{.19f,.20f,.88f},Pants,2,FRotator::ZeroRotator},
        {TEXT("LegR"),{0,17,44},{.19f,.20f,.88f},Pants,2,FRotator::ZeroRotator},
        {TEXT("ArmL"),{0,-40,106},{.15f,.17f,.92f},Uniform,2,FRotator::ZeroRotator},
        {TEXT("ArmR"),{0,40,106},{.15f,.17f,.92f},Uniform,2,FRotator::ZeroRotator},
        {TEXT("SleeveBandL"),{0,-40,101},{.158f,.178f,.035f},Reflective,0,FRotator::ZeroRotator},
        {TEXT("SleeveBandR"),{0,40,101},{.158f,.178f,.035f},Reflective,0,FRotator::ZeroRotator},
        {TEXT("BootL"),{6,-17,9},{.38f,.23f,.14f},Black,0,FRotator::ZeroRotator},
        {TEXT("BootR"),{6,17,9},{.38f,.23f,.14f},Black,0,FRotator::ZeroRotator},
        {TEXT("DutyBelt"),{0,0,91},{.36f,.62f,.075f},Black,0,FRotator::ZeroRotator},
        {TEXT("BeltBuckle"),{18,0,91},{.035f,.12f,.09f},Brass,0,FRotator::ZeroRotator},
        {TEXT("Badge"),{18,0,134},{.035f,.105f,.11f},Brass,0,FRotator::ZeroRotator},
        {TEXT("ShoulderL"),{0,-27,153},{.30f,.17f,.055f},Uniform,0,FRotator::ZeroRotator},
        {TEXT("ShoulderR"),{0,27,153},{.30f,.17f,.055f},Uniform,0,FRotator::ZeroRotator},
        {TEXT("Radio"),{12,-25,145},{.12f,.115f,.17f},Black,0,FRotator::ZeroRotator},
        {TEXT("RadioAntenna"),{12,-28,160},{.018f,.018f,.12f},Metal,2,FRotator::ZeroRotator},
        {TEXT("Flashlight"),{13,49,54},{.065f,.065f,.25f},Metal,2,FRotator(0,90,0)},
        {TEXT("FlashlightLens"),{27,49,54},{.07f,.07f,.07f},FLinearColor(.48f,.38f,.19f),1,FRotator::ZeroRotator},
        {TEXT("GloveL"),{0,-40,57},{.10f,.11f,.12f},Black,1,FRotator::ZeroRotator},
        {TEXT("GloveR"),{0,40,57},{.10f,.11f,.12f},Black,1,FRotator::ZeroRotator}
    };
    for (const auto& Piece : Pieces)
    {
        auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Piece.Name); Mesh->SetupAttachment(GuardVisualRoot);
        Mesh->SetStaticMesh(Piece.Shape == 1 ? Sphere.Object : Piece.Shape == 2 ? Cylinder.Object : Cube.Object);
        Mesh->SetRelativeLocation(Piece.Position); Mesh->SetRelativeRotation(Piece.Rotation); Mesh->SetRelativeScale3D(Piece.Scale);
        if (GuardMaterial.Succeeded())
        {
            if (UMaterialInstanceDynamic* Tint = Mesh->CreateAndSetMaterialInstanceDynamicFromMaterial(0, GuardMaterial.Object))
                Tint->SetVectorParameterValue(TEXT("Color"), Piece.Color);
        }
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        const FName PieceName(Piece.Name);
        if (PieceName == TEXT("Torso")) GuardTorso = Mesh;
        else if (PieceName == TEXT("Head")) GuardHead = Mesh;
        else if (PieceName == TEXT("ArmL")) GuardArmL = Mesh;
        else if (PieceName == TEXT("ArmR")) GuardArmR = Mesh;
        else if (PieceName == TEXT("LegL")) GuardLegL = Mesh;
        else if (PieceName == TEXT("LegR")) GuardLegR = Mesh;
    }
}
void ALBEnemy::BeginPlay()
{
    Super::BeginPlay();
    for (TActorIterator<ALBDirector> It(GetWorld()); It; ++It) { Director=*It; break; }
    SetActorHiddenInGame(true);
}
bool ALBEnemy::ClearPath(FVector From,FVector To,bool bDoorsBlock) const
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(LBPath),false,this);
    if (Director && Director->Player) Params.AddIgnoredActor(Director->Player);
    FCollisionObjectQueryParams Objects(ECC_WorldStatic);
    if (bDoorsBlock)
    {
        Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
        if(Director)for(ALBDoor* Door:Director->Doors)if(Door->bOpen)Params.AddIgnoredActor(Door);
    }
    // The guard is a wide, roughly 210 cm tall visual. Keep the route clearance
    // capsule close to that silhouette so corner-cutting cannot push it into walls.
    return !GetWorld()->SweepSingleByObjectType(Hit,From+FVector(0,0,110),To+FVector(0,0,110),FQuat::Identity,Objects,FCollisionShape::MakeCapsule(42,105),Params);
}
void ALBEnemy::BuildNavigation()
{
    GridW=84; GridH=64;
    Walkable.SetNumZeroed(GridW*GridH);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(LBGrid),false,this);
    for(int32 Y=0;Y<GridH;++Y) for(int32 X=0;X<GridW;++X)
    {
        FVector P=GridOrigin+FVector(X*CellSize,Y*CellSize,0);
        FHitResult Ground;
        bool bFloor=GetWorld()->LineTraceSingleByObjectType(Ground,P+FVector(0,0,30),P-FVector(0,0,80),FCollisionObjectQueryParams(ECC_WorldStatic),Params);
        Walkable[Y*GridW+X]=bFloor && ClearPath(P,P+FVector(.01f,0,0));
    }
    UE_LOG(LogTemp,Display,TEXT("LB_NAV built %d nodes"),Walkable.Num());
}
bool ALBEnemy::FindRoute(FVector Destination)
{
    Route.Reset(); RouteIndex=0;
    if (Walkable.IsEmpty()) BuildNavigation();
    auto Nearest=[&](FVector P) {
        int32 Best=INDEX_NONE; float Dist=FLT_MAX;
        for(int32 I=0;I<Walkable.Num();++I) if(Walkable[I])
        {
            FVector V=GridOrigin+FVector((I%GridW)*CellSize,(I/GridW)*CellSize,0);
            float D=FVector::DistSquared2D(P,V);
            if(D<Dist && ClearPath(P,V)) { Best=I; Dist=D; }
        }
        return Best;
    };
    int32 Start=Nearest(GetActorLocation()), Goal=Nearest(Destination);
    if(Start==INDEX_NONE || Goal==INDEX_NONE) return false;
    TArray<float> Cost; Cost.Init(FLT_MAX,Walkable.Num());
    TArray<int32> Parent; Parent.Init(INDEX_NONE,Walkable.Num());
    TArray<int32> Open={Start}; TSet<int32> Closed; Cost[Start]=0;
    auto Pos=[&](int32 I){return GridOrigin+FVector((I%GridW)*CellSize,(I/GridW)*CellSize,0);};
    while(!Open.IsEmpty())
    {
        int32 BestAt=0; float BestScore=FLT_MAX;
        for(int32 K=0;K<Open.Num();++K) { float V=Cost[Open[K]]+FVector::Dist2D(Pos(Open[K]),Pos(Goal)); if(V<BestScore){BestScore=V;BestAt=K;} }
        int32 Current=Open[BestAt]; Open.RemoveAtSwap(BestAt);
        if(Current==Goal)
        {
            for(int32 I=Goal;I!=Start && I!=INDEX_NONE;I=Parent[I]) Route.Insert(Pos(I),0);
            if(ClearPath(Pos(Goal),Destination)) Route.Add(FVector(Destination.X,Destination.Y,0));
            return true;
        }
        Closed.Add(Current);
        int32 CX=Current%GridW,CY=Current/GridW;
        for(int32 DY=-1;DY<=1;++DY) for(int32 DX=-1;DX<=1;++DX)
        {
            if(!DX&&!DY) continue;
            int32 NX=CX+DX,NY=CY+DY;
            if(NX<0||NY<0||NX>=GridW||NY>=GridH)continue;
            int32 N=NY*GridW+NX;
            if(!Walkable[N]||Closed.Contains(N))continue;
            if(DX&&DY && (!Walkable[CY*GridW+NX] || !Walkable[NY*GridW+CX]))continue;
            bool bDoorBlocked=false;
            if(Director) for(ALBDoor* Door:Director->Doors) if(Door->bLocked && FVector::Dist2D(Pos(N),Door->GetActorLocation()+Door->GetActorRightVector()*65)<95) {bDoorBlocked=true;break;}
            if(bDoorBlocked)continue;
            float NewCost=Cost[Current]+CellSize*((DX&&DY)?1.4142f:1.f);
            if(NewCost<Cost[N]) {Cost[N]=NewCost;Parent[N]=Current;Open.AddUnique(N);}
        }
    }
    return false;
}
bool ALBEnemy::HasSight() const
{
    if(!Director||!Director->Player||!Director->IsEnemyActive())return false;
    FVector Eyes=GetActorLocation()+FVector(0,0,175);
    FVector P=Director->Player->GetActorLocation()+FVector(0,0,50);
    FVector D=P-Eyes;
    if(D.Size()>Director->Settings->SightRange) return false;
    if(FVector::DotProduct(GetActorForwardVector(),D.GetSafeNormal2D())<FMath::Cos(FMath::DegreesToRadians(Director->Settings->SightFullAngle*.5f)))return false;
    FHitResult Hit; FCollisionQueryParams Params(SCENE_QUERY_STAT(LBSight),false,this);
    const bool bHit=GetWorld()->LineTraceSingleByChannel(Hit,Eyes,P,ECC_Visibility,Params);
    return !bHit || Hit.GetActor()==Director->Player;
}
void ALBEnemy::Hear(FVector Position,int32 Priority,float Timestamp)
{
    if(!Director||!Director->IsEnemyActive()||HasSight())return;
    if(Director->Stage==ELBStage::Escape&&Director->bExit)return;
    if(Timestamp<LastSoundTime || (FMath::IsNearlyEqual(Timestamp,LastSoundTime,.001f)&&Priority<LastSoundPriority))return;
    LastSoundTime=Timestamp; LastSoundPriority=Priority;
    Target=Position; State=ELBEnemyState::Investigate; Wait=0; Repath=0;
}
void ALBEnemy::BeginFinalChase()
{
    if(!Director||!Director->Player||!Director->IsEnemyActive()||Director->Stage!=ELBStage::Escape||!Director->bExit)return;
    Target=Director->Player->GetActorLocation();
    if(State==ELBEnemyState::FinalChase)return;
    State=ELBEnemyState::FinalChase;
    LastSeen=Target;LostSight=0;Wait=0;Repath=0;Route.Reset();RouteIndex=0;
    SetActorHiddenInGame(false);
    Director->PlayEnemySound(Director->Settings->Warning,GetActorLocation(),1.f,false);
}
void ALBEnemy::ResetEnemy(const FTransform& Transform,ELBEnemyState NewState)
{
    if(Director&&!Director->IsDebugEnemyEnabled())NewState=ELBEnemyState::Inactive;
    SetActorTransform(Transform); State=NewState; Target=GetActorLocation();
    bSeesPlayer=false; Wait=0; LostSight=0; Repath=0; StepTime=0; Route.Reset(); RouteIndex=0; LastSoundTime=-1000; LastSoundPriority=0;
    LastAnimationLocation=GetActorLocation(); bHasAnimationLocation=true; WalkBlend=0;
    if(GuardVisualRoot)GuardVisualRoot->SetRelativeLocation(FVector::ZeroVector);
    SetActorEnableCollision(NewState!=ELBEnemyState::Inactive);
    SetActorHiddenInGame(NewState==ELBEnemyState::Inactive);
}
void ALBEnemy::UpdateGuardAnimation(float DT,float ObservedSpeed)
{
    AnimationClock+=DT;
    const bool bWalking=ObservedSpeed>12.f;
    WalkBlend=FMath::FInterpTo(WalkBlend,bWalking?1.f:0.f,DT,bWalking?7.f:4.5f);
    const float SpeedAlpha=FMath::Clamp(ObservedSpeed/320.f,.3f,1.f);
    WalkPhase=FMath::Fmod(WalkPhase+DT*FMath::Lerp(6.5f,13.5f,SpeedAlpha)*WalkBlend,2.f*PI);
    const float Stride=FMath::Sin(WalkPhase);
    const float IdleBreath=FMath::Sin(AnimationClock*2.1f);
    const float IdleSway=FMath::Sin(AnimationClock*.8f);
    const float WalkBob=FMath::Abs(FMath::Sin(WalkPhase))*3.2f*WalkBlend;
    if(GuardVisualRoot)GuardVisualRoot->SetRelativeLocation(FVector(0,0,WalkBob+IdleBreath*.55f));
    if(GuardTorso)GuardTorso->SetRelativeRotation(FRotator(IdleBreath*.45f+FMath::Sin(WalkPhase*2.f)*2.1f*WalkBlend,0,Stride*1.0f*WalkBlend));
    if(GuardHead)
    {
        const float LookAround=(State==ELBEnemyState::Search||State==ELBEnemyState::Investigate)?IdleSway*3.5f:IdleSway*1.2f;
        GuardHead->SetRelativeRotation(FRotator(IdleBreath*.3f+FMath::Sin(WalkPhase*2.f+.35f)*1.5f*WalkBlend,LookAround*(1.f-WalkBlend),0));
    }
    if(GuardArmL)GuardArmL->SetRelativeRotation(FRotator(-Stride*19.f*WalkBlend+IdleSway*.8f*(1.f-WalkBlend),0,0));
    if(GuardArmR)GuardArmR->SetRelativeRotation(FRotator(Stride*19.f*WalkBlend-IdleSway*.8f*(1.f-WalkBlend),0,0));
    if(GuardLegL)GuardLegL->SetRelativeRotation(FRotator(Stride*22.f*WalkBlend,0,0));
    if(GuardLegR)GuardLegR->SetRelativeRotation(FRotator(-Stride*22.f*WalkBlend,0,0));
}
void ALBEnemy::MoveAlongRoute(float DT,float Speed)
{
    if(RouteIndex>=Route.Num())return;
    // Smooth corners only when the full body fits through the shortcut.
    while(RouteIndex+1<Route.Num() && ClearPath(GetActorLocation(),Route[RouteIndex+1])) ++RouteIndex;
    FVector Delta=Route[RouteIndex]-GetActorLocation(); Delta.Z=0;
    if(Delta.Size()<22){++RouteIndex;return;}
    FVector Next=GetActorLocation()+Delta.GetSafeNormal()*FMath::Min(Speed*DT,Delta.Size());
    if(Director) for(ALBDoor* Door:Director->Doors)
    {
        FVector Center=Door->GetActorLocation()+Door->GetActorRightVector()*65;
        if(FVector::Dist2D(GetActorLocation(),Center)<150)
        {
            if(Door->bLocked && FVector::Dist2D(Next,Center)<95) { Repath=0;return; }
            if(!Door->bLocked)Door->SetOpen(true,true);
        }
    }
    if(ClearPath(GetActorLocation(),Next))
    {
        SetActorLocation(Next); SetActorRotation(FRotator(0,Delta.Rotation().Yaw,0));
        StepTime-=DT;
        if(StepTime<=0) {StepTime=(State==ELBEnemyState::Chase||State==ELBEnemyState::FinalChase)?.4f:.7f;Director->PlayEnemySound(Director->Settings->Footstep,GetActorLocation(),.85f);}
    }
    else {Repath=0;}
}
void ALBEnemy::Tick(float DT)
{
    Super::Tick(DT);
    if(!Director||!Director->IsEnemyActive()||Director->Grace>0)return;
    const FVector CurrentAnimationLocation=GetActorLocation();
    const float ObservedSpeed=bHasAnimationLocation?FVector::Dist2D(CurrentAnimationLocation,LastAnimationLocation)/FMath::Max(DT,KINDA_SMALL_NUMBER):0.f;
    LastAnimationLocation=CurrentAnimationLocation; bHasAnimationLocation=true;
    UpdateGuardAnimation(DT,ObservedSpeed);
    const ULBSettings* S=Director->Settings;
    SetActorHiddenInGame(false);
    bSeesPlayer=HasSight();
    // Exit opening locks the target to the player, independently of perception.
    // Ordinary sight/hearing/search rules continue to apply before this stage.
    const bool bFinalChase=Director->Stage==ELBStage::Escape&&Director->bExit;
    if(bFinalChase)
    {
        if(State!=ELBEnemyState::FinalChase)BeginFinalChase();
        Target=Director->Player->GetActorLocation();LastSeen=Target;LostSight=0;Wait=0;
    }
    else if(bSeesPlayer)
    {
        if(State!=ELBEnemyState::Chase){Wait=1.f;Director->PlayEnemySound(S->Warning,GetActorLocation(),1.f,false);}
        State=ELBEnemyState::Chase; LostSight=0; LastSeen=Director->Player->GetActorLocation(); Target=LastSeen;
    }
    else if(State==ELBEnemyState::Chase)
    {
        LostSight+=DT; Target=LastSeen;
        if(LostSight>=S->LostSightSeconds){State=ELBEnemyState::Search;Wait=0;Target=LastSeen;Repath=0;}
    }
    const FVector PlayerLocation=Director->Player->GetActorLocation();
    if(FVector::Dist2D(PlayerLocation,GetActorLocation())<57 && FMath::Abs(PlayerLocation.Z-96)<80 && ClearPath(GetActorLocation(),FVector(PlayerLocation.X,PlayerLocation.Y,0),true))
    {Director->Capture();return;}
    if(State==ELBEnemyState::Patrol && (Route.IsEmpty()||FVector::Dist2D(Target,GetActorLocation())<45))
    {
        if(PatrolPoints.IsEmpty())return;
        Target=PatrolPoints[PatrolIndex++%PatrolPoints.Num()]; Repath=0;
    }
    float Distance=FVector::Dist2D(GetActorLocation(),Target);
    if(State==ELBEnemyState::Chase && Wait>0){Wait-=DT;return;}
    if((State==ELBEnemyState::Investigate||State==ELBEnemyState::Search) && (Distance<55 || (Repath>0&&Route.IsEmpty())))
    {
        Wait+=DT;
        SetActorRotation(FRotator(0,GetActorRotation().Yaw+DT*24,0));
        const float Duration=State==ELBEnemyState::Investigate?S->InvestigationTime:S->SearchSeconds;
        if(Wait>=Duration){State=ELBEnemyState::Patrol;Route.Reset();Repath=0;Wait=0;}
        return;
    }
    Repath-=DT;
    const bool bChasing=State==ELBEnemyState::Chase||State==ELBEnemyState::FinalChase;
    if(Repath<=0) {FindRoute(Target);Repath=bChasing?.55f:2.f;}
    MoveAlongRoute(DT,bChasing?S->ChaseSpeed:S->PatrolSpeed);
}
