#include "LBFramework.h"
#include "Algo/Reverse.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace1D.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/ScopeExit.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr double LockedDoorClearance = 95.0;
constexpr float FinalChaseMultiplier = 2.f;

void FrameCaptor(const ALBEnemy& Captor, FVector& Eye, FRotator& Look)
{
    const FVector Delta = Captor.GetActorLocation() - Eye;
    const FVector Facing = Delta.GetSafeNormal2D(SMALL_NUMBER, -Captor.GetActorForwardVector());
    // Back the view up within the player's capsule without moving either actor.
    Eye -= Facing * FMath::Clamp(76.0 - Delta.Size2D(), 0.0, 47.0);
    static const FName FaceBone(TEXT("headfront"));
    const USkeletalMeshComponent* Rig = Captor.MonsterMesh;
    // The school monster's face marker is just below the painted mouth.
    FVector Aim = Captor.GetActorLocation() + FVector(0, 0, 182);
    if (Rig && Rig->GetBoneIndex(FaceBone) != INDEX_NONE)
        Aim = Rig->GetBoneLocation(FaceBone) + FVector(0, 0, 9) + Captor.GetActorRightVector() * 3.0;
    Look = (Aim - Eye).Rotation();
}
}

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
    ApplyOpenState(bValue, bInstant, true);
}
void ALBDoor::SetOpenSilently(bool bValue)
{
    ApplyOpenState(bValue, true, false);
}
void ALBDoor::ApplyOpenState(bool bValue, bool bInstant, bool bPlaySound)
{
    if (bValue && bLocked) return;
    const bool bChanged = bOpen != bValue;
    bOpen = bValue;
    // An open leaf cannot snag a capsule or obstruct the second doorway.
    Leaf->SetCollisionEnabled(bOpen ? ECollisionEnabled::QueryOnly : ECollisionEnabled::QueryAndPhysics);
    Leaf->SetCollisionResponseToAllChannels(bOpen ? ECR_Ignore : ECR_Block);
    Leaf->SetCollisionResponseToChannel(ECC_GameTraceChannel2,ECR_Block);
    if (bInstant) Hinge->SetRelativeRotation(FRotator(0,bOpen ? OpenAngle : 0,0));
    if (bChanged && bPlaySound)
    {
        for (TActorIterator<ALBDirector> It(GetWorld()); It; ++It)
        {
            USoundBase* Sound = It->AudioPalette && It->AudioPalette->WoodenDoor
                ? It->AudioPalette->WoodenDoor.Get() : It->Settings->DoorSound.Get();
            It->PlaySound(Sound, Leaf->GetComponentLocation(), .78f);
            break;
        }
    }
}
void ALBDoor::ResetDoor() { bLocked = false; SetOpenSilently(bDefaultOpen); }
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
void ALBPlayer::FaceCaptor()
{
    ALBEnemy* Captor = Director ? Director->Enemy.Get() : nullptr;
    if (!Captor || !Controller) return;

    const FVector ToEnemy = Captor->GetActorLocation() - GetActorLocation();
    const FVector Facing = ToEnemy.GetSafeNormal2D(SMALL_NUMBER, -Captor->GetActorForwardVector());
    Captor->SetActorRotation((-Facing).Rotation());
    // The sprint pose leans into the camera. Return to the upright pose
    // immediately, including when the enemy was behind us and not rendering.
    if (UAnimSingleNodeInstance* Motion = Captor->MonsterMesh->GetSingleNodeInstance())
    {
        Motion->SetAnimationAsset(Motion->GetCurrentAsset(), true);
        Captor->MonsterMesh->TickAnimation(0.f, false);
        Captor->MonsterMesh->RefreshBoneTransforms();
    }
    FVector Eye = GetFirstPersonCameraComponent()->GetComponentLocation();
    FRotator Look;
    FrameCaptor(*Captor, Eye, Look);
    Controller->SetControlRotation(Look);
    GetFirstPersonCameraComponent()->SetWorldRotation(Look);
}

void ALBPlayer::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    Super::CalcCamera(DeltaTime, OutResult);
    if (!Director || (!Director->Menu.IsEmpty() && Director->Menu != TEXT("Puzzle"))) return;
    if (Director->bCaptured && Director->Enemy)
    {
        FrameCaptor(*Director->Enemy, OutResult.Location, OutResult.Rotation);
        return;
    }

    const float Strength = Director->GetThreatStrength();
    if (Strength <= 0.f || !Director->IsEnemyActive()) return;
    // Offset only the rendered POV. Mouse input and interaction traces stay stable.
    const double T = GetWorld()->GetTimeSeconds();
    OutResult.Rotation += FRotator(
        1.20 * FMath::Sin(T * 54.0) + .56 * FMath::Cos(T * 83.0),
        1.36 * FMath::Cos(T * 43.0) + .65 * FMath::Sin(T * 73.0),
         .92 * FMath::Sin(T * 31.0)) * Strength;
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
void ALBPlayer::ToggleFlashlight()
{
    if (!CanMove()) return;
    Flashlight->ToggleVisibility();
    if (Director->AudioPalette)
        Director->PlaySound(Director->AudioPalette->FlashlightSwitch, GetActorLocation(), 1.55f, false);
}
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
    BodyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
    SetRootComponent(BodyRoot);
    GuardVisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("GuardVisualRoot"));
    GuardVisualRoot->SetupAttachment(BodyRoot);

    MonsterMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("MonsterMesh"));
    MonsterMesh->SetupAttachment(GuardVisualRoot);
    MonsterMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MonsterMesh->SetGenerateOverlapEvents(false);
    MonsterMesh->SetCanEverAffectNavigation(false);
    // The imported rig faces +Y, with the pelvis offset from the FBX origin.
    MonsterMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
    MonsterMesh->SetRelativeLocation(FVector(10.f, 8.f, 0.f));
    MonsterMesh->SetRelativeScale3D(FVector(1.05f));

    static ConstructorHelpers::FObjectFinder<USkeletalMesh> Rig(
        TEXT("/Game/LastBroadcast/SchoolMonster/SK_SchoolMonster.SK_SchoolMonster"));
    static ConstructorHelpers::FObjectFinder<UBlendSpace1D> Motion(
        TEXT("/Game/LastBroadcast/SchoolMonster/BS_SchoolMonster.BS_SchoolMonster"));
    MonsterMesh->SetSkeletalMeshAsset(Rig.Object);
    MonsterMesh->AnimationData.AnimToPlay = Motion.Object;
    MonsterMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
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
    float Radius = 42.f;
    if (bDoorsBlock)
    {
        // At arm's reach the end of the sweep is the player's centre. A full
        // guard capsule there would overlap the wall even on the same side.
        if (Director && Director->Player)
            Radius = FMath::Clamp(Director->Player->GetCapsuleComponent()->GetScaledCapsuleRadius() - 1.f, 1.f, Radius);
        Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
        if(Director)for(ALBDoor* Door:Director->Doors)if(Door->bOpen)Params.AddIgnoredActor(Door);
    }
    // The guard is a wide, roughly 210 cm tall visual. Keep the route clearance
    // capsule close to that silhouette so corner-cutting cannot push it into walls.
    return !GetWorld()->SweepSingleByObjectType(Hit,From+FVector(0,0,110),To+FVector(0,0,110),FQuat::Identity,Objects,FCollisionShape::MakeCapsule(Radius,105),Params);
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
    Route.Reset();
    RouteIndex = 0;
    if (Walkable.IsEmpty()) BuildNavigation();

    // Player targets are capsule centres. The guard's route and clearance sweeps
    // start at foot height, including under the lintel of an open door.
    const FVector Origin = GetActorLocation();
    Destination.Z = GridOrigin.Z;
    TArray<FVector, TInlineAllocator<4>> LockedDoors;
    if (Director)
    {
        for (const ALBDoor* Door : Director->Doors)
        {
            if (!Door->bLocked) continue;
            FVector Center = Door->GetActorLocation() + Door->GetActorRightVector() * 65;
            Center.Z = GridOrigin.Z;
            LockedDoors.Add(Center);
            // Stay on the target's side of the lock, just outside its exclusion
            // radius. The normal capture sweep must still clear the closed leaf.
            const FVector Offset = Destination - Center;
            if (Offset.SizeSquared2D() < FMath::Square(LockedDoorClearance))
                Destination = Center + Offset.GetSafeNormal2D() * (LockedDoorClearance + .5);
        }
    }
    auto BlockedByLock = [&](const FVector& A, const FVector& B)
    {
        for (const FVector& Center : LockedDoors)
        {
            const FVector Closest = FMath::ClosestPointOnSegment(Center, A, B);
            if (FVector::DistSquared2D(Center, Closest) < FMath::Square(LockedDoorClearance)) return true;
        }
        return false;
    };
    // A player fits closer to a wall than the guard. Keep the actual AI
    // target, but choose a nearby foothold for the larger movement capsule.
    auto Fits = [&](const FVector& P) { return ClearPath(P, P + FVector(0, 0, .01)); };
    if (!Fits(Destination))
    {
        double BestDistance = MAX_dbl;
        FVector Approach = Destination;
        for (int32 Y = -1; Y <= 1; ++Y)
        for (int32 X = -1; X <= 1; ++X)
        {
            if (!X && !Y) continue;
            const FVector Candidate = Destination + FVector(16 * X, 16 * Y, 0);
            const double Distance = FVector::DistSquared2D(Origin, Candidate);
            if (Distance < BestDistance && !BlockedByLock(Candidate, Candidate) && Fits(Candidate))
            {
                BestDistance = Distance;
                Approach = Candidate;
            }
        }
        if (BestDistance == MAX_dbl) return false;
        Destination = Approach;
    }
    if (BlockedByLock(Origin, Origin) || BlockedByLock(Destination, Destination)) return false;
    if (!BlockedByLock(Origin, Destination) && ClearPath(Origin, Destination))
    {
        Route.Add(Destination);
        return true;
    }

    auto Pos = [&](int32 I) { return GridOrigin + FVector((I % GridW) * CellSize, (I / GridW) * CellSize, 0); };
    auto Nearest = [&](const FVector& P)
    {
        // Expand from the rounded cell. Stop as soon as no unvisited cell
        // could be closer, instead of sweeping to distant cells across school.
        const int32 X = FMath::Clamp(FMath::RoundToInt((P.X - GridOrigin.X) / CellSize), 0, GridW - 1);
        const int32 Y = FMath::Clamp(FMath::RoundToInt((P.Y - GridOrigin.Y) / CellSize), 0, GridH - 1);
        int32 Best = INDEX_NONE;
        double DistanceSq = MAX_dbl;
        for (int32 R = 0; R < FMath::Max(GridW, GridH); ++R)
        {
            for (int32 Row = FMath::Max(0, Y - R); Row <= FMath::Min(GridH - 1, Y + R); ++Row)
            for (int32 Col = FMath::Max(0, X - R); Col <= FMath::Min(GridW - 1, X + R); ++Col)
            {
                if (FMath::Abs(Col - X) != R && FMath::Abs(Row - Y) != R) continue;
                const int32 I = Row * GridW + Col;
                if (!Walkable[I]) continue;
                const FVector V = Pos(I);
                const double D = FVector::DistSquared2D(P, V);
                if (D < DistanceSq && !BlockedByLock(P, V) && ClearPath(P, V))
                {
                    Best = I;
                    DistanceSq = D;
                }
            }
            if (DistanceSq <= FMath::Square((R + .5) * CellSize)) break;
            if (R == 0 && !Fits(P)) break;
        }
        return Best;
    };
    const int32 Start = Nearest(Origin);
    const int32 Goal = Nearest(Destination);
    if (Start == INDEX_NONE || Goal == INDEX_NONE) return false;

    // A* with an octile lower bound for the same eight-direction grid.
    struct FOpenNode { int32 Index; float Score; };
    auto LowerScore = [](const FOpenNode& A, const FOpenNode& B)
    {
        return A.Score == B.Score ? A.Index < B.Index : A.Score < B.Score;
    };
    TArray<FOpenNode> Open;
    TArray<float> Cost;
    TArray<int32> Parent;
    TArray<uint8> Closed;
    Cost.Init(FLT_MAX, Walkable.Num());
    Parent.Init(INDEX_NONE, Walkable.Num());
    Closed.SetNumZeroed(Walkable.Num());
    Cost[Start] = 0;
    Open.Add({Start, 0.f});
    constexpr float Diagonal = 1.41421356f;
    while (!Open.IsEmpty())
    {
        FOpenNode Node;
        Open.HeapPop(Node, LowerScore, EAllowShrinking::No);
        const int32 Current = Node.Index;
        if (Closed[Current]) continue;
        if (Current == Goal)
        {
            // Keep the first reachable cell. The guard can be offset from the
            // grid beside a door jamb, where going directly to cell two clips it.
            for (int32 I = Goal; I != INDEX_NONE; I = Parent[I]) Route.Add(Pos(I));
            Algo::Reverse(Route);
            Route.Add(Destination);
            return true;
        }
        Closed[Current] = 1;
        const int32 CX = Current % GridW, CY = Current / GridW;
        for (int32 DY = -1; DY <= 1; ++DY)
        for (int32 DX = -1; DX <= 1; ++DX)
        {
            if (!DX && !DY) continue;
            const int32 NX = CX + DX, NY = CY + DY;
            if (NX < 0 || NY < 0 || NX >= GridW || NY >= GridH) continue;
            const int32 N = NY * GridW + NX;
            if (!Walkable[N] || Closed[N]) continue;
            if (DX && DY && (!Walkable[CY * GridW + NX] || !Walkable[NY * GridW + CX])) continue;
            const float NewCost = Cost[Current] + CellSize * ((DX && DY) ? Diagonal : 1.f);
            if (NewCost >= Cost[N]) continue;
            if (!LockedDoors.IsEmpty() && BlockedByLock(Pos(Current), Pos(N))) continue;
            Cost[N] = NewCost;
            Parent[N] = Current;
            const int32 AX = FMath::Abs(NX - Goal % GridW), AY = FMath::Abs(NY - Goal / GridW);
            const float Estimate = CellSize * (FMath::Max(AX, AY) + (Diagonal - 1.f) * FMath::Min(AX, AY));
            Open.HeapPush(FOpenNode{N, NewCost + Estimate}, LowerScore);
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
    if (Director->Grace <= 0.f) Director->SetThreatStrength(1.f);
    LastSeen=Target;LostSight=0;Wait=0;Repath=0;Route.Reset();RouteIndex=0;
    SetActorHiddenInGame(false);
    Director->PlayEnemySound(Director->EnemyAlert(), GetActorLocation(), .9f, false);
}
void ALBEnemy::ResetEnemy(const FTransform& Transform,ELBEnemyState NewState)
{
    if (Director) Director->SetThreatStrength(0.f);
    if(Director&&!Director->IsDebugEnemyEnabled())NewState=ELBEnemyState::Inactive;
    SetActorTransform(Transform); State=NewState; Target=GetActorLocation();
    bSeesPlayer=false; Wait=0; LostSight=0; Repath=0; StepTime=0; Route.Reset(); RouteIndex=0; LastSoundTime=-1000; LastSoundPriority=0;
    UpdateMonsterAnimation(0.f);
    SetActorEnableCollision(NewState!=ELBEnemyState::Inactive);
    SetActorHiddenInGame(NewState==ELBEnemyState::Inactive);
}
void ALBEnemy::UpdateMonsterAnimation(float ObservedSpeed)
{
    UAnimSingleNodeInstance* Motion = MonsterMesh->GetSingleNodeInstance();
    if (!Motion) return;

    // BS_SchoolMonster fades directly between gait samples. The actor owns
    // displacement; animation rate follows the planted foot speed in cm/s.
    float Gait = 0.f;
    float Rate = 1.f;
    if (ObservedSpeed > 5.f)
    {
        float StrideSpeed = 130.f;
        switch (State)
        {
        case ELBEnemyState::Patrol:
            Gait = 25.f; break;
        case ELBEnemyState::Search:
        case ELBEnemyState::Investigate:
            Gait = 50.f; StrideSpeed = 80.f; break;
        case ELBEnemyState::Chase:
            Gait = 75.f; StrideSpeed = 465.f; break;
        case ELBEnemyState::FinalChase:
            Gait = 100.f; StrideSpeed = 240.f; break;
        default:
            break;
        }
        if (Gait > 0.f)
            Rate = FMath::Clamp(ObservedSpeed / (StrideSpeed * MonsterMesh->GetComponentScale().X),
                .55f, State == ELBEnemyState::FinalChase ? 1.6f * FinalChaseMultiplier : 1.6f);
    }
    Motion->SetBlendSpacePosition(FVector(Gait, 0.f, 0.f));
    Motion->SetPlayRate(Rate);
}
void ALBEnemy::MoveAlongRoute(float DT,float Speed)
{
    if(RouteIndex>=Route.Num())return;
    // Smooth corners only when the full body fits through the shortcut.
    while(RouteIndex+1<Route.Num() && ClearPath(GetActorLocation(),Route[RouteIndex+1])) ++RouteIndex;
    FVector Delta=Route[RouteIndex]-GetActorLocation(); Delta.Z=0;
    // Keep a corner until the following segment is clear, even at low speed.
    if(Delta.IsNearlyZero(.01f)){++RouteIndex;return;}
    FVector Next=GetActorLocation()+Delta.GetSafeNormal()*FMath::Min(Speed*DT,Delta.Size());
    if(Director) for(ALBDoor* Door:Director->Doors)
    {
        FVector Center=Door->GetActorLocation()+Door->GetActorRightVector()*65;
        if(FVector::Dist2D(GetActorLocation(),Center)<150)
        {
            if(Door->bLocked && FVector::Dist2D(Next,Center)<LockedDoorClearance) { Repath=0;return; }
            if(!Door->bLocked && !Door->bOpen)Door->SetOpen(true,true);
        }
    }
    if(ClearPath(GetActorLocation(),Next))
    {
        SetActorLocation(Next); SetActorRotation(FRotator(0,Delta.Rotation().Yaw,0));
        StepTime-=DT;
        if (StepTime <= 0)
        {
            StepTime = State == ELBEnemyState::FinalChase ? .4f / FinalChaseMultiplier
                : State == ELBEnemyState::Chase ? .4f : .7f;
            Director->PlayEnemySound(Director->NextEnemyFootstep(), GetActorLocation(), .9f);
        }
    }
    else {Repath=0;}
}
void ALBEnemy::Tick(float DT)
{
    Super::Tick(DT);
    // Measure this frame only. Waiting, blocked paths and cutscenes must
    // settle into idle, and checkpoint teleports must never count as steps.
    const FVector StartLocation = GetActorLocation();
    ON_SCOPE_EXIT
    {
        if (!IsHidden())
            UpdateMonsterAnimation(FVector::Dist2D(StartLocation, GetActorLocation()) / FMath::Max(DT, KINDA_SMALL_NUMBER));
    };
    if(!Director||!Director->IsEnemyActive()||Director->Grace>0)return;
    const ULBSettings* S=Director->Settings;
    SetActorHiddenInGame(false);
    bSeesPlayer=HasSight();
    // Exit opening locks the target to the player, independently of perception.
    // Ordinary sight/hearing/search rules continue to apply before this stage.
    const bool bFinalChase=Director->Stage==ELBStage::Escape&&Director->bExit;
    Director->UpdateThreatFeedback(bSeesPlayer || bFinalChase, DT);
    if(bFinalChase)
    {
        if(State!=ELBEnemyState::FinalChase)BeginFinalChase();
        Target=Director->Player->GetActorLocation();LastSeen=Target;LostSight=0;Wait=0;
    }
    else if(bSeesPlayer)
    {
        if (State != ELBEnemyState::Chase)
        {
            Wait = 1.f;
            Director->PlayEnemySound(Director->EnemyAlert(), GetActorLocation(), .9f, false);
        }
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
    const float Speed = bChasing ? S->ChaseSpeed : S->PatrolSpeed;
    MoveAlongRoute(DT, bFinalChase ? Speed * FinalChaseMultiplier : Speed);
}
