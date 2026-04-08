#include "GamePlay/UltraPawn.h"
#include "DrawDebugHelpers.h"
#include "Components/CapsuleComponent.h"
#include "Components/SplineComponent.h"
#include "Kismet/KismetMathLibrary.h"

// 定义日志类别
DEFINE_LOG_CATEGORY(LogUltraPawn);

AUltraPawn::AUltraPawn()
{
    // 设置此角色在每帧调用 Tick()
    PrimaryActorTick.bCanEverTick = true;
    // 创建碰撞体组件
    Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
    RootComponent = Capsule;
    Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics); // 启用碰撞
    Capsule->SetCollisionObjectType(ECC_Pawn); // 设置碰撞对象类型（可选）
    Capsule->SetCollisionResponseToAllChannels(ECR_Block); // 关键：对所有通道都 Block
    // 创建弹簧臂组件
    SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
    SpringArm->SetupAttachment(RootComponent);
    SpringArm->bUsePawnControlRotation = false; // 相机不跟随控制器旋转
    SpringArm->TargetArmLength = 0.f; // 相机与 Pawn 的距离，避免相机穿模
    SpringArm->bDoCollisionTest = true; // 开启碰撞检测
    // 创建相机组件
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName); // 连接到弹簧臂
    Camera->bUsePawnControlRotation = false; // 相机不跟随控制器旋转
    // 创建样条线组件
    Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
    Spline->SetupAttachment(RootComponent);
    Spline->Duration = Duration; // 周期校正
    // 样条线使用绝对坐标、旋转、缩放
    Spline->SetUsingAbsoluteLocation(true);
    Spline->SetUsingAbsoluteRotation(true);
    Spline->SetUsingAbsoluteScale(true);
}

void AUltraPawn::BeginPlay()
{
    Super::BeginPlay();
    // 检测射线初始化
    TraceLine = FVector(0.f, 0.f, TraceLimit);
    // 缓存初始视角
    ResetDefaultView(GetActorLocation(), GetActorRotation(), 0.f);
    // 广播相机状态改变事件
    BroadcastCameraPosition(&DefaultLocation);
    // 广播偏航角
    BroadcastYawChange(DefaultRotation.Yaw);
}

void AUltraPawn::BroadcastCameraPosition(const FVector* Location)
{
    FVector HitDown, HitUp;
    // 相机位置向上和向下分别发射射线
    const FVector UpVector = GetActorUpVector();
    const bool bHitUp = LineTrace(*Location + UpVector, *Location + TraceLine, &HitUp);
    const bool bHitDown = LineTrace(*Location - UpVector, *Location - TraceLine, &HitDown);
    // 上下均未无碰撞，不更新相机状态
    if (!bHitUp && !bHitDown)
    {
        return;
    }
    // 确认当前状态跟之前的不一致，广播相机状态改变事件
    if (const bool bResult = !bHitUp && bHitDown; bResult != bAboveGround)
    {
        bAboveGround = bResult;
        UE_LOG(LogUltraPawn, Log, TEXT("DEBUG: 相机位于：%s"), bAboveGround ? TEXT("地上") : TEXT("地下"));
        OnGroundCrossed.Broadcast(bResult ? ECameraPosition::AboveGround : ECameraPosition::UnderGround);
    }
};

void AUltraPawn::BroadcastMouseLocation(const FVector* Location) const
{
    // 旋转模式
    if (bRotation)
    {
        OnMousePicked.Broadcast(*Location, RotationButton);
        return;
    }
    // 右键旋转，左键平移
    if (RotationButton == EMouseButton::Right)
    {
        OnMousePicked.Broadcast(*Location, EMouseButton::Left);
        return;
    }
    // 左键旋转，右键平移
    OnMousePicked.Broadcast(*Location, EMouseButton::Right);
};

void AUltraPawn::BroadcastYawChange(const float Yaw)
{
    // 根据阈值，减少广播频率
    if (FMath::Abs(PrevYaw - Yaw) < MinDeltaYaw)
    {
        return;
    }
    // 每次广播前，更新偏航角缓存
    PrevYaw = Yaw;
    OnYawChanged.Broadcast(Yaw);
}

bool AUltraPawn::CheckInterpRequest(FVector* NextLocation)
{
    // 飞行起始点之间如无障碍
    if (!LineTrace(SourceLocation, TargetLocation, NextLocation))
    {
        UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 飞行起始点之间如无障碍"));
        return SpringArm->bDoCollisionTest;
    }
    // 相机在地下
    const FVector Location = GetActorLocation();
    const FVector UpVector = GetActorUpVector();
    FVector HitUpCamera;
    if (LineTrace(Location + TraceLine, Location, &HitUpCamera))
    {
        UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 相机在地下"));
        // 地下飞地上，为避免飞行终点不在地上，目标点进行偏移
        InsertPrefixTarget(1.0f);
        return false;
    }
    // 距离目标点太近
    if (FVector::Distance(*NextLocation, TargetLocation) < MinDistanceToActor)
    {
        UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 距离目标点太近"));
        return false;
    }
    // 检测目标点被第三方 Actor 包围
    FVector HitDown, HitUp;
    const bool bHitUp = LineTrace(TargetLocation + TraceLine, TargetLocation + UpVector, &HitUp);
    const bool bHitDown = LineTrace(TargetLocation - TraceLine, TargetLocation - UpVector, &HitDown);
    if (bHitUp && bHitDown)
    {
        UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 检测到目标点被第三方 Actor 包围"));
        return false;
    }
    // 地上飞地下
    if (bHitUp && HitUp.Z > TargetLocation.Z)
    {
        UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 检测目标点在地下"));
        // 地上飞地下，为避免飞行终点不在地下，目标点进行偏移
        InsertPrefixTarget(-1.f);
        return false;
    }
    // 检测目标点位于 Actor 表面
    if (bHitDown && FMath::IsNearlyZero(HitDown.Z - TargetLocation.Z))
    {
        UE_LOG(LogUltraPawn, Log, TEXT("FIXED: 检测目标点位于 Actor 表面，则进行偏移"));
        TargetLocation = HitDown - UpVector;
    }
    // 检测目标点位于 Actor 背面
    if (bHitUp && FMath::IsNearlyZero(HitUp.Z - TargetLocation.Z))
    {
        UE_LOG(LogUltraPawn, Log, TEXT("FIXED: 检测目标点位于 Actor 背面，则进行偏移"));
        TargetLocation = HitUp - UpVector;
    }
    return SpringArm->bDoCollisionTest;
}

void AUltraPawn::DrawLine(const FVector* Start, const FVector* End, const FColor Color) const
{
    if (DrawDebug)
    {
        DrawDebugLine(GetWorld(), *Start, *End, Color, true);
    }
}

void AUltraPawn::DrawPoint(const FVector* Location) const
{
    if (DrawDebug)
    {
        DrawDebugPoint(GetWorld(), *Location, 10.f, FColor::Green, false, 10.f);
    }
}

void AUltraPawn::FlyTo(const FVector Location, const FRotator Rotation, const float Distance, const float InDuration)
{
    SourceLocation = GetActorLocation();
    SourceRotation = GetActorRotation();
    // 设置飞行终点
    TargetLocation = Location;
    TargetRotation = Rotation;
    // 设置飞行样条线
    Spline->ClearSplinePoints();
    Spline->AddSplineWorldPoint(SourceLocation);
    // 检查是否要开启碰撞检测
    FVector NextLocation;
    bCollisionTest = CheckInterpRequest(&NextLocation);
    // 碰撞开启后，插值规避障碍
    if (bCollisionTest)
    {
        InterpSplinePoints(&NextLocation);
    }
    Spline->AddSplineWorldPoint(TargetLocation);
    // 样条线强制改为直线段，避免曲线导致的视角异常
    for (int i = 0; i < Spline->GetNumberOfSplinePoints(); i++)
    {
        Spline->SetSplinePointType(i, ESplinePointType::Linear, false);
    }
    Spline->UpdateSpline();
    // 飞行距离太短
    const float Length = Spline->GetSplineLength();
    if (Length - Distance <= 0.f)
    {
        UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 距离短于阈值，无需飞行"));
        return;
    }
    // 更新样条线周期
    Spline->Duration = InDuration * Length / (Length - Distance);
    // 飞行标记归零，开始飞行
    Duration = InDuration;
    Progress = 0.f;
}

void AUltraPawn::Focus(AActor* TargetActor, float Distance, const float InDuration)
{
    SourceLocation = GetActorLocation();
    SourceRotation = GetActorRotation();
    // 设置飞行终点
    TargetLocation = TargetActor->GetActorLocation();
    // 设置飞行样条线，若 Actor 在地面上，需要对路径插值，保证飞行路线高于地面
    Spline->ClearSplinePoints();
    Spline->AddSplineWorldPoint(SourceLocation);
    // 检查是否要开启碰撞检测
    FVector NextLocation;
    bCollisionTest = CheckInterpRequest(&NextLocation);
    // 碰撞开启后，插值规避障碍
    if (bCollisionTest)
    {
        InterpSplinePoints(&NextLocation);
    }
    Spline->AddSplineWorldPoint(TargetLocation);
    // 样条线强制改为直线段，避免曲线导致的视角异常
    for (int i = 0; i < Spline->GetNumberOfSplinePoints(); i++)
    {
        Spline->SetSplinePointType(i, ESplinePointType::Linear, false);
    }
    Spline->UpdateSpline();
    // 修正到 Actor 的距离
    if (FMath::IsNearlyZero(Distance))
    {
        Distance = MinDistanceToActor;
    }
    // 飞行距离太短
    const float Length = Spline->GetSplineLength();
    if (Length <= Distance)
    {
        UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 距离短于阈值，无需飞行"));
        return;
    }
    // 更新样条线周期
    Spline->Duration = InDuration * Length / (Length - Distance);
    // 获取最终视角
    TargetRotation = Spline->GetWorldRotationAtTime(InDuration);
    // 飞行标记归零，开始飞行
    Duration = InDuration;
    Progress = 0.f;
}

FPawnPosition AUltraPawn::GetView() const
{
    FPawnPosition PawnPosition;
    PawnPosition.Location = GetActorLocation();
    PawnPosition.Rotation = GetActorRotation();
    PawnPosition.ArmLength = SpringArm->TargetArmLength;
    return PawnPosition;
}

float AUltraPawn::InitPanStepAboveGround()
{
    const FVector LineStart = GetActorLocation();
    const FVector LineEnd = LineStart - TraceLine;
    MouseLocation = FVector(0.f, 0.f, 0.f);
    // 拾取鼠标坐标，以鼠标到相机距离的二十分之一作为平移速度
    if (PickMouseLocation(&MouseLocation))
    {
        const float Distance = FVector::Distance(MouseLocation, GetActorLocation());
        UE_LOG(LogUltraPawn, Log, TEXT("DEBUG: 鼠标到相机距离(%.2f)的二十分之一作为平移速度"), Distance);
        return Distance / -20.f;
    }
    // 未拾取到鼠标坐标，以相机离地高度的十分之一作为平移速度
    if (LineTrace(LineStart, LineEnd, &MouseLocation))
    {
        UE_LOG(LogUltraPawn, Log, TEXT("DEBUG: 相机离地高度的十分之一作为平移速度"));
        return (LineStart.Z - MouseLocation.Z) / -10.f;
    }
    // 没有坐标和相机高度，使用配置中的平移速度
    UE_LOG(LogUltraPawn, Log, TEXT("DEBUG: 没有坐标和相机高度，使用配置中的平移速度"));
    return -PanSpeedFixed;
}

void AUltraPawn::InitSphericalCoordinate()
{
    // 极点坐标拾取
    PickMouseLocation(&MouseLocation);
    // 计算极轴
    const FVector Location = GetActorLocation();
    Radius = FVector::Distance(MouseLocation, Location);
    // 极轴为零，则极点归零，相机自转
    if (FMath::IsNearlyZero(Radius))
    {
        UE_LOG(LogUltraPawn, Log, TEXT("BREAKING: 极轴为零，则极点归零，相机自转"));
        MouseLocation = FVector(0.f, 0.f, 0.f);
        return;
    }
    // 计算初始化偏航角及俯仰角
    Theta = FMath::RadiansToDegrees(FMath::Acos((Location.Z - MouseLocation.Z) / Radius));
    Phi = FMath::RadiansToDegrees(FMath::Atan2(Location.Y - MouseLocation.Y, Location.X - MouseLocation.X));
}

FVector AUltraPawn::InitZoomLineAboveGround()
{
    const FVector LineStart = GetActorLocation();
    const FVector LineEnd = LineStart - TraceLine;
    MouseLocation = FVector(0.f, 0.f, 0.f);
    // 拾取鼠标坐标，计算相机到坐标的距离
    if (PickMouseLocation(&MouseLocation))
    {
        UE_LOG(LogUltraPawn, Log, TEXT("FIXED: 拾取鼠标坐标，计算相机到坐标的距离"));
        return (MouseLocation - LineStart) * 10.f;
    }
    // 根据相机离地高度调节缩放线
    if (LineTrace(LineStart, LineEnd, &MouseLocation))
    {
        UE_LOG(LogUltraPawn, Log, TEXT("FIXED: 根据相机离地高度调节缩放线"));
        return (MouseLocation.Z - LineStart.Z) * GetActorForwardVector();
    }
    // 没有坐标和相机高度，直接设置缩放线
    UE_LOG(LogUltraPawn, Log, TEXT("FIXED: 没有坐标和相机高度，直接设置缩放线"));
    return GetActorForwardVector() * 10000.f;
};

void AUltraPawn::InsertPrefixTarget(const float Direction) const
{
    // 计算插值点
    const float Scale = MinDistanceToActor / FVector::Distance(SourceLocation, TargetLocation);
    FVector PrefixTarget = TargetLocation - (TargetLocation - SourceLocation) * Scale;
    // 射线检测
    const FVector Start = PrefixTarget + GetActorUpVector() * Direction;
    const FVector End = PrefixTarget + TraceLine * Direction;
    LineTrace(Start, End, &PrefixTarget);
    // 地上模式，校正 Z
    if (Direction > 0.f && PrefixTarget.Z < TargetLocation.Z)
    {
        UE_LOG(LogUltraPawn, Log, TEXT("FIXED: 地上点位校正"));
        PrefixTarget.Z = TargetLocation.Z;
        Spline->AddSplineWorldPoint(PrefixTarget);
    }
    // 地下模式，校正 Z
    if (Direction < 0.f && PrefixTarget.Z > TargetLocation.Z)
    {
        UE_LOG(LogUltraPawn, Log, TEXT("FIXED: 地下点位校正"));
        PrefixTarget.Z = TargetLocation.Z;;
        Spline->AddSplineWorldPoint(PrefixTarget);
    }
};

void AUltraPawn::InterpSplinePoints(FVector* NextLocation) const
{
    const FVector OffsetZ = FVector(0.f, 0.f, MinDistanceToGround);
    FVector LocationOnGround;
    // 迭代到阈值
    for (int Counter = 0; Counter < MaxInterpPoints; Counter++)
    {
        // 检测贴地坐标
        if (!LineTrace(*NextLocation + OffsetZ, *NextLocation - OffsetZ, &LocationOnGround))
        {
            // 若失败则偏移后再来一次，若再次失败，插值结束
            if (!LineTrace(
                *NextLocation + (TargetLocation - *NextLocation).GetSafeNormal(),
                *NextLocation - TraceLine,
                &LocationOnGround))
            {
                UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 检测贴地坐标失败，插值结束"));
                Counter = MaxInterpPoints;
                continue;
            }
        }
        // 矫正坐标，使其贴地
        *NextLocation = LocationOnGround + OffsetZ;
        // 若 i 点位到 i-2 点位无障碍，无需保留 i-1 点位
        for (int Num = Spline->GetNumberOfSplinePoints(); Num > 2; Num--)
        {
            FVector LocationStraight;
            if (!LineTrace(Spline->GetWorldLocationAtSplinePoint(Num - 2), *NextLocation, &LocationStraight))
            {
                UE_LOG(LogUltraPawn, Log, TEXT("DEBUG: 新点位到前跨点位无障碍，无需保留前一点位"));
                Spline->RemoveSplinePoint(Num - 1, false);
            }
        }
        // 添加到样条线
        Spline->AddSplineWorldPoint(*NextLocation);
        UE_LOG(LogUltraPawn, Log, TEXT("DEBUG: 第%i次插值"), Counter);
        // 距离目标点太近，插值结束
        if (FVector::Distance(*NextLocation, TargetLocation) < MinDistanceToActor)
        {
            UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 插值点距离目标点太近，插值结束"));
            Counter = MaxInterpPoints;
            continue;
        }
        // 检测下一碰撞点
        if (!LineTrace(*NextLocation, TargetLocation, NextLocation))
        {
            UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 检测下一碰撞点失败，插值结束"));
            Counter = MaxInterpPoints;
        }
    }
};

bool AUltraPawn::LineTrace(const FVector& Start, const FVector& End, FVector* HitLocation) const
{
    FHitResult Result;
    FCollisionQueryParams Params;
    Params.AddIgnoredActor(this);
    // 执行射线检测，仅检测 Visibility 通道
    const bool bHit = GetWorld()->LineTraceSingleByChannel(Result, Start, End, ECC_Visibility, Params);
    // 调试绘制，碰撞点数据更新
    if (bHit)
    {
        DrawLine(&Start, &Result.Location, FColor::Green);
        DrawLine(&Result.Location, &End, FColor::Red);
        DrawPoint(&Result.Location);
        *HitLocation = Result.Location;
    }
    else
    {
        DrawLine(&Start, &End, FColor::Green);
    }
    return bHit;
};

void AUltraPawn::MoveByFlying(const float DeltaTime)
{
    // 飞行进度更新
    Progress += DeltaTime;
    // 避免飞行位移量溢出，越过 Actor
    if (Progress > Duration)
    {
        UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 飞行位移量溢出，即将越过 Actor"));
        bCollisionTest = SpringArm->bDoCollisionTest;
        return;
    }
    // 从样条线获取坐标
    const FVector NextLocation = Spline->GetWorldLocationAtTime(Progress);
    // 根据起始旋转方向，计算当前旋转方向
    const FRotator NextRotation = FMath::RInterpTo(
        SourceRotation,
        TargetRotation,
        Progress / Duration,
        1.f);
    // 飞行时无需更新样条线
    SetActorLocationAndRotation(NextLocation, NextRotation, bCollisionTest);
    // 广播相机状态
    BroadcastCameraPosition(&NextLocation);
    // 广播偏航角
    BroadcastYawChange(NextRotation.Yaw);
}

void AUltraPawn::MoveByKeyboard()
{
    const FVector Input = KeyboardInputForward + KeyboardInputBackward;
    // 步长为零
    if (Input.IsNearlyZero())
    {
        return;
    }
    // 计算位移量
    const FVector KeyboardStep = Input.X * GetActorForwardVector() +
        Input.Y * GetActorRightVector() +
        Input.Z * GetActorUpVector();
    const FVector Location = GetActorLocation();
    const FVector Offset = KeyboardStep * MovementSpeed * 50.f;
    const FVector NextLocation = Location + Offset;
    // 更新样条线并位移
    if (Spline->GetNumberOfSplinePoints() == 0.f)
    {
        Spline->AddSplineWorldPoint(Location);
    }
    Spline->AddSplineWorldPoint(NextLocation);
    AddActorWorldOffset(Offset, bCollisionTest);
    // 广播相机状态
    BroadcastCameraPosition(&NextLocation);
}

void AUltraPawn::MoveByMouse(const float DeltaTime)
{
    // 计算位移量
    const FVector MovementForward = GetActorForwardVector() * MouseOffset.Y;
    const FVector MovementRight = GetActorRightVector() * MouseOffset.X;
    FVector Offset = (MovementForward + MovementRight) * PanStep;
    Offset.Z = 0.f;
    // 插值
    const FVector Location = GetActorLocation();
    const FVector NextLocation = FMath::VInterpTo(Location, Location + Offset, DeltaTime, InterpSpeed);
    // 更新样条线并位移
    Spline->AddSplineWorldPoint(NextLocation);
    SetActorLocation(NextLocation, bCollisionTest);;
    // 广播相机状态
    BroadcastCameraPosition(&NextLocation);
}

void AUltraPawn::MoveByWheel(const float DeltaTime)
{
    // 滚轮累计值过低，避免画面抖动
    if (FMath::Abs(ZoomValue) < 0.1f)
    {
        UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 滚轮累计值过低，避免画面抖动"));
        ZoomValue = 0.f;
        return;
    }
    // 高度到达阈值，不再允许缩小视野
    const FVector Location = GetActorLocation();
    if (ZoomValue < 0.f && Location.Z > ZoomLimitHeight)
    {
        UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 高度到达阈值，不再允许缩小视野"));
        return;
    }
    // 计算步长
    const float Direction = ZoomValue > 0.f ? -1.f : 1.f;
    ZoomValue += 0.1f * Direction;
    UE_LOG(LogUltraPawn, Log, TEXT("DEBUG: 因滚轮输入移动相机，方向：%f，累计值：%f"), Direction, ZoomValue);
    // 更新缩放量
    ZoomLine = InitZoomLineAboveGround();
    const FVector Offset = ZoomLine * ZoomSpeed * DeltaTime * Direction;
    const FVector NextLocation = Location + Offset;
    // 缩放距离短于阈值，不再允许放大视野
    if (Direction > 0.f && FVector::Distance(Location, NextLocation) < ZoomLimitDistance)
    {
        UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 缩放距离短于阈值，不再允许放大视野"));
        return;
    }
    // 高度即将到达阈值，不再允许缩小视野
    if (Direction < 0.f && Offset.Z + Location.Z > ZoomLimitHeight)
    {
        UE_LOG(LogUltraPawn, Warning, TEXT("BREAKING: 高度即将到达阈值，不再允许缩小视野"));
        return;
    }
    // 更新样条线并位移
    Spline->AddSplineWorldPoint(NextLocation);
    Spline->UpdateSpline();
    AddActorWorldOffset(Offset, bCollisionTest);
    // 广播相机状态
    BroadcastCameraPosition(&NextLocation);
}

void AUltraPawn::OnKeyDownA()
{
    KeyboardInputBackward.Y = -1.f;
}

void AUltraPawn::OnKeyDownD()
{
    KeyboardInputForward.Y = 1.f;
}

void AUltraPawn::OnKeyDownE()
{
    KeyboardInputForward.Z = 1.f;
}

void AUltraPawn::OnKeyDownQ()
{
    KeyboardInputBackward.Z = -1.f;
}

void AUltraPawn::OnKeyDownS()
{
    KeyboardInputBackward.X = -1.f;
}

void AUltraPawn::OnKeyDownW()
{
    KeyboardInputForward.X = 1.f;
}

void AUltraPawn::OnKeyUpA()
{
    KeyboardInputBackward.Y = 0.f;
}

void AUltraPawn::OnKeyUpD()
{
    KeyboardInputForward.Y = 0.f;
}

void AUltraPawn::OnKeyUpE()
{
    KeyboardInputForward.Z = 0.f;
}

void AUltraPawn::OnKeyUpQ()
{
    KeyboardInputBackward.Z = 0.f;
}

void AUltraPawn::OnKeyUpS()
{
    KeyboardInputBackward.X = 0.f;
}

void AUltraPawn::OnKeyUpW()
{
    KeyboardInputForward.X = 0.f;
}

void AUltraPawn::OnMouseDrag(const FVector MouseAxis)
{
    // 交互未激活
    if (!(bRotation ^ bTranslation))
    {
        return;
    }
    // 鼠标未移动
    if (MouseAxis.IsNearlyZero())
    {
        return;
    }
    // 鼠标移动量叠加
    MouseOffset += MouseAxis;
}

void AUltraPawn::OnMousePressLeft()
{
    // 每次交互前清空样条线
    Spline->ClearSplinePoints();
    Spline->AddSplineWorldPoint(GetActorLocation());
    // 根据配置的旋转按键，判断当前操作模式
    if (RotationButton == EMouseButton::Left)
    {
        bRotation = true;
        // 初始化视角旋转的球坐标
        InitSphericalCoordinate();
    }
    else
    {
        bTranslation = true;
        // 根据相机离地高度调节平移速度
        PanStep = InitPanStepAboveGround();
    }
}

void AUltraPawn::OnMousePressRight()
{
    // 每次交互前清空样条线
    Spline->ClearSplinePoints();
    Spline->AddSplineWorldPoint(GetActorLocation());
    // 根据配置的旋转按键，判断当前操作模式
    if (RotationButton == EMouseButton::Right)
    {
        bRotation = true;
        // 初始化视角旋转的球坐标
        InitSphericalCoordinate();
    }
    else
    {
        bTranslation = true;
        // 根据相机离地高度调节平移速度
        PanStep = InitPanStepAboveGround();
    }
}

void AUltraPawn::OnMouseReleaseLeft()
{
    // 广播鼠标拾取坐标
    if (MouseOffset.IsNearlyZero())
    {
        BroadcastMouseLocation(&MouseLocation);
    }
    if (RotationButton == EMouseButton::Left)
    {
        bRotation = false;
    }
    else
    {
        bTranslation = false;
    }
    MouseLocation = FVector(0.f, 0.f, 0.f);
    MouseOffset = FVector(0.f, 0.f, 0.f);
}

void AUltraPawn::OnMouseReleaseRight()
{
    // 广播鼠标拾取坐标
    if (MouseOffset.IsNearlyZero())
    {
        BroadcastMouseLocation(&MouseLocation);
    }
    if (RotationButton == EMouseButton::Right)
    {
        bRotation = false;
    }
    else
    {
        bTranslation = false;
    }
    MouseLocation = FVector(0.f, 0.f, 0.f);
    MouseOffset = FVector(0.f, 0.f, 0.f);
}

void AUltraPawn::OnMouseWheel(const float Value)
{
    // 排除无滚动的情况
    if (FMath::IsNearlyZero(Value))
    {
        return;
    }
    // 每次缩放前先清理样条线
    Spline->ClearSplinePoints();
    Spline->AddSplineWorldPoint(GetActorLocation());
    // 更新缩放值
    ZoomValue = -Value;
    UE_LOG(LogUltraPawn, Log, TEXT("DEBUG: 滚轮输入：%f，累计值：%f"), Value, ZoomValue);
}

void AUltraPawn::OnSpaceBarReleased()
{
    ResetView(ResetDuration);
}

bool AUltraPawn::PickMouseLocation(FVector* HitLocation)
{
    // ✅ 检查 PlayerController
    const APlayerController* PlayerController = GetWorld()->GetFirstPlayerController();
    if (!PlayerController)
    {
        UE_LOG(LogUltraPawn, Error, TEXT("BREAKING: 未找到 PlayerController"));
        return false;
    }
    // ✅ 鼠标的屏幕坐标转换为世界坐标
    FVector MouseDirection;
    if (!PlayerController->DeprojectMousePositionToWorld(MouseLocation, MouseDirection))
    {
        UE_LOG(LogUltraPawn, Error, TEXT("BREAKING: 屏幕坐标无法转换为世界坐标"));
        return false;
    }
    return LineTrace(MouseLocation, MouseLocation + MouseDirection * TraceLimit, HitLocation);
}

void AUltraPawn::ResetDefaultView(const FVector Location, const FRotator Rotation, const float InDuration)
{
    DefaultLocation = Location;
    DefaultRotation = Rotation;
    // 若过渡时长小于等于零，只更改参数，不执行重置程序
    if (InDuration <= 0.f)
    {
        return;
    }
    ResetView(InDuration);
}

void AUltraPawn::ResetView(const float InDuration)
{
    // 清理所有视角控制
    bRotation = false;
    bTranslation = false;
    Progress = Duration;
    ZoomValue = 0.f;
    // 获取当前相机信息
    SourceLocation = GetActorLocation();
    SourceRotation = GetActorRotation();
    // 设置飞行终点
    TargetLocation = DefaultLocation;
    TargetRotation = DefaultRotation;
    // 飞行路线插值
    Spline->ClearSplinePoints();
    Spline->AddSplineWorldPoint(SourceLocation);
    Spline->AddSplineWorldPoint(TargetLocation);
    Spline->UpdateSpline();
    // 飞行标记归零，开始飞行
    Spline->Duration = InDuration;
    bCollisionTest = false;
    Duration = InDuration;
    Progress = 0.f;
}

void AUltraPawn::RotateByCamera()
{
    FRotator Rotation = GetActorRotation();
    Rotation.Pitch = FMath::Clamp(Rotation.Pitch + MouseOffset.Y * RotationSpeed * -0.1, -85.f, 85.f);
    Rotation.Yaw = Rotation.Yaw + MouseOffset.X * RotationSpeed * 0.01;
    SetActorRotation(Rotation);
    // 广播偏航角
    BroadcastYawChange(Rotation.Yaw);
}

void AUltraPawn::RotateByTarget(const float DeltaTime)
{
    // 更新球坐标旋转角
    Theta = Theta + MouseOffset.Y * RotationSpeed * 0.01f;
    Phi = Phi + MouseOffset.X * RotationSpeed * 0.01f;
    // 计算位移
    const float θ = FMath::DegreesToRadians(Theta);
    const float φ = FMath::DegreesToRadians(Phi);
    const float X = Radius * FMath::Sin(θ) * FMath::Cos(φ);
    const float Y = Radius * FMath::Sin(θ) * FMath::Sin(φ);
    const float Z = Radius * FMath::Cos(θ);
    // 计算 Location 和 Rotation
    const FVector EndLocation = MouseLocation + FVector(X, Y, Z);
    const FRotator EndRotation = UKismetMathLibrary::FindLookAtRotation(EndLocation, MouseLocation);
    // 插值
    const FVector NextLocation = FMath::VInterpTo(GetActorLocation(), EndLocation, DeltaTime, InterpSpeed);
    FRotator NextRotation = FMath::RInterpTo(GetActorRotation(), EndRotation, DeltaTime, InterpSpeed);
    NextRotation.Roll = 0.f;
    // 更新样条线并旋转
    Spline->AddSplineWorldPoint(NextLocation);
    SetActorLocationAndRotation(NextLocation, NextRotation, bCollisionTest);
    // 广播相机状态
    BroadcastCameraPosition(&NextLocation);
    // 广播偏航角
    BroadcastYawChange(NextRotation.Yaw);
}

void AUltraPawn::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    // 绑定键盘 A/D/E/Q/S/W 按压事件
    Input->BindKey(EKeys::A, IE_Pressed, this, &AUltraPawn::OnKeyDownA);
    Input->BindKey(EKeys::D, IE_Pressed, this, &AUltraPawn::OnKeyDownD);
    Input->BindKey(EKeys::E, IE_Pressed, this, &AUltraPawn::OnKeyDownE);
    Input->BindKey(EKeys::Q, IE_Pressed, this, &AUltraPawn::OnKeyDownQ);
    Input->BindKey(EKeys::S, IE_Pressed, this, &AUltraPawn::OnKeyDownS);
    Input->BindKey(EKeys::W, IE_Pressed, this, &AUltraPawn::OnKeyDownW);
    // 绑定键盘 A/D/E/Q/S/W 释放事件
    Input->BindKey(EKeys::A, IE_Released, this, &AUltraPawn::OnKeyUpA);
    Input->BindKey(EKeys::D, IE_Released, this, &AUltraPawn::OnKeyUpD);
    Input->BindKey(EKeys::E, IE_Released, this, &AUltraPawn::OnKeyUpE);
    Input->BindKey(EKeys::Q, IE_Released, this, &AUltraPawn::OnKeyUpQ);
    Input->BindKey(EKeys::S, IE_Released, this, &AUltraPawn::OnKeyUpS);
    Input->BindKey(EKeys::W, IE_Released, this, &AUltraPawn::OnKeyUpW);
    // 绑定鼠标左/右键按压事件
    Input->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AUltraPawn::OnMousePressLeft);
    Input->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AUltraPawn::OnMousePressRight);
    // 绑定鼠标左/右键释放事件
    Input->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AUltraPawn::OnMouseReleaseLeft);
    Input->BindKey(EKeys::RightMouseButton, IE_Released, this, &AUltraPawn::OnMouseReleaseRight);
    // 绑定鼠标推拽事件
    Input->BindVectorAxis(EKeys::Mouse2D, this, &AUltraPawn::OnMouseDrag);
    // 绑定滚轮滚动事件
    Input->BindAxisKey(EKeys::MouseWheelAxis, this, &AUltraPawn::OnMouseWheel);
    // 绑定键盘 SpaceBar 释放事件，视角重制
    Input->BindKey(EKeys::SpaceBar, IE_Released, this, &AUltraPawn::OnSpaceBarReleased);
}

void AUltraPawn::Tick(const float DeltaTime)
{
    Super::Tick(DeltaTime);
    // ✅ 检查 SpringArm 是否有效
    if (!SpringArm)
    {
        UE_LOG(LogUltraPawn, Error, TEXT("BREAKING: 未找到 SpringArm"));
        return;
    }
    // ✅ 检查 Owner 是否有效（防止 Pawn 被销毁）
    if (!GetOwner())
    {
        UE_LOG(LogUltraPawn, Error, TEXT("BREAKING: 未找到 Owner"));
        return;
    }
    // 飞行未结束，根据样条线进行变换
    if (Progress < Duration)
    {
        MoveByFlying(DeltaTime);
        return;
    }
    // 缩放未执行完，根据鼠标指向或前向向量进行变换
    if (ZoomValue != 0.f)
    {
        MoveByWheel(DeltaTime);
        return;
    }
    // 平移已激活，根据鼠标拖拽进行平移
    if (bTranslation)
    {
        MoveByMouse(DeltaTime);
        return;
    }
    // 旋转未激活，根据键盘输入进行平移
    if (!bRotation)
    {
        MoveByKeyboard();
        return;
    }
    // 极点为零，相机自转
    if (MouseLocation.IsNearlyZero())
    {
        RotateByCamera();
        return;
    }
    // 鼠标拾取极点，拖拽进行旋转
    RotateByTarget(DeltaTime);
}
