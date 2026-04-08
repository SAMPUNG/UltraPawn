#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Keyboard.h"
#include "PawnPosition.h"
#include "UltraPawn.generated.h"

UENUM(BlueprintType)
enum class ECameraPosition : uint8 {
    AboveGround    UMETA(DisplayName = "地面以上"),
    UnderGround    UMETA(DisplayName = "地面以下"),
};

UENUM(BlueprintType)
enum class EMouseButton : uint8 {
    Left    UMETA(DisplayName = "鼠标左键"),
    Right   UMETA(DisplayName = "鼠标右键"),
};

// 相机穿越地表事件
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnGroundCrossed, ECameraPosition, CameraPosition);
// 偏航角变更事件
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnYawChanged, float, Yaw);
// 坐标拾取事件
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMousePicked, FVector, MouseLocation, EMouseButton, MouseButton);

// 自定义定义日志类别
DECLARE_LOG_CATEGORY_EXTERN(LogUltraPawn, Log, All);

UCLASS()
class CVEFUNCTIONPLUGIN_API AUltraPawn : public APawn
{
    GENERATED_BODY()

public:
    // 构造函数
    AUltraPawn();
    
    // 相机组件
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ultra Pawn")
    TObjectPtr<class UCameraComponent> Camera;
    
    // 碰撞体组件
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ultra Pawn")
    TObjectPtr<class UCapsuleComponent> Capsule;

    // 调试绘制
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Debug")
    bool DrawDebug = false;

    // 视角飞行
    UFUNCTION(BlueprintCallable, Category = "Ultra Pawn")
    void FlyTo(FVector Location, FRotator Rotation, float Distance, float InDuration);

    // 视角聚焦到 Actor
    UFUNCTION(BlueprintCallable, Category = "Ultra Pawn")
    void Focus(AActor* TargetActor, float Distance, float InDuration);

    // 获取当前视角
    UFUNCTION(BlueprintCallable, Category = "Ultra Pawn")
    FPawnPosition GetView() const;

    // 插值速度
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Speed")
    float InterpSpeed = 1.f;

    // 飞行路线插值限制
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Debug")
    int MaxInterpPoints = 999;

    // 聚焦到 Actor 时的最短距离
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Debug")
    float MinDistanceToActor = 1000.f;

    // 飞行时规避障碍的距离
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Debug")
    float MinDistanceToGround = 3500.f;

    // 偏航角变更检测阈值
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Debug")
    float MinDeltaYaw = 1.f;

    // 位移速度
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Speed")
    float MovementSpeed = 1.f;
    
    // 相机状态改变事件：地上/地下
    UPROPERTY(BlueprintAssignable)
    FOnGroundCrossed OnGroundCrossed;
    
    // 鼠标坐标拾取事件
    UPROPERTY(BlueprintAssignable)
    FOnMousePicked OnMousePicked;
    
    // 航向角变化事件
    UPROPERTY(BlueprintAssignable)
    FOnYawChanged OnYawChanged;

    // 视角平移修复速度
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Speed")
    float PanSpeedFixed = 1000.f;

    // 默认视角重置
    UFUNCTION(BlueprintCallable, Category = "Ultra Pawn")
    void ResetDefaultView(FVector Location, FRotator Rotation, float InDuration);

    // 视角重置默认时长(Space Bar)
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Debug")
    float ResetDuration = 1.0f;

    // 视角重置
    UFUNCTION(BlueprintCallable, Category = "Ultra Pawn")
    void ResetView(float InDuration);

    // 视角旋转速度
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Speed")
    float RotationSpeed = 1.0f;

    // 视角旋转键位（鼠标左/右键）
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Debug")
    EMouseButton RotationButton = EMouseButton::Right;

    // 样条线组件
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ultra Pawn")
    TObjectPtr<class USplineComponent> Spline;

    // 相机弹簧臂组件
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ultra Pawn")
    TObjectPtr<class USpringArmComponent> SpringArm;
    
    // 射线检测长度
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Debug")
    float TraceLimit = 10000000.f;

    // 缩放距离短于阈值，不再允许放大视野
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Debug")
    float ZoomLimitDistance = 50.f;

    // 高度到达阈值，不再允许缩小视野
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Debug")
    float ZoomLimitHeight = 7500000.f;

    // 视角缩放速度
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ultra Pawn | Speed")
    float ZoomSpeed = 1.0f;

protected:
    // Called when the game starts or when spawned
    virtual void BeginPlay() override;

    // 设置输入组件
    virtual void SetupPlayerInputComponent(class UInputComponent* Input) override;

    // Called every frame
    virtual void Tick(float DeltaTime) override;

private:
    // 广播相机是否处于地面之上
    void BroadcastCameraPosition(const FVector* Location);
    // 广播鼠标拾取坐标
    void BroadcastMouseLocation(const FVector* Location) const;
    // 广播偏航角变化
    void BroadcastYawChange(const float Yaw);

    // 相机状态：地上/地下
    bool bAboveGround = false;
    // 视角飞行时无视碰撞
    bool bCollisionTest = true;
    // 鼠标右/左键激活视角旋转功能
    bool bRotation = false;
    // 鼠标左/右键激活视角平移功能
    bool bTranslation = false;

    // 检查是否需要插值
    bool CheckInterpRequest(FVector* NextLocation);
    
    // 关卡初始位置
    FVector DefaultLocation;
    // 关卡初始方向
    FRotator DefaultRotation;

    // 绘制射线检测用于调试
    void DrawLine(const FVector* Start, const FVector* End, const FColor Color) const;
    // 绘制点位检测用于调试
    void DrawPoint(const FVector* Location) const;
    
    // 视角飞行时长(秒)
    float Duration = 3.f;

    // 初始化视角平移速度
    float InitPanStepAboveGround();
    // 初始化视角旋转的球坐标系
    void InitSphericalCoordinate();
    // 初始化视野缩放线
    FVector InitZoomLineAboveGround();
    
    // 寻找飞行目标点前插值点，保证相机与目标同处地上/地下
    void InsertPrefixTarget(const float Direction) const;

    // 飞行路线插值
    void InterpSplinePoints(FVector* NextLocation) const;
    
    // 正向键盘输入，X/Y/Z 分别表示 前/右/上，接收 W/D/E 的输入
    FVector KeyboardInputForward;
    // 反向键盘输入，X/Y/Z 分别表示 后/左/下，接收 S/A/Q 的输入
    FVector KeyboardInputBackward;

    // 射线检测
    bool LineTrace(const FVector& Start, const FVector& End, FVector* HitLocation) const;
    
    // 鼠标拾取坐标/视角旋转球坐标中心
    FVector MouseLocation;
    // 鼠标拖拽距离(Axis)
    FVector MouseOffset;

    // 基于飞行参数位移
    void MoveByFlying(const float DeltaTime);
    // 基于键盘参数位移
    void MoveByKeyboard();
    // 基于鼠标拖拽位移
    void MoveByMouse(const float DeltaTime);
    // 基于滚轮转动位移
    void MoveByWheel(const float DeltaTime);

    // 键盘 A 被按压
    void OnKeyDownA();
    // 键盘 D 被按压
    void OnKeyDownD();
    // 键盘 E 被按压
    void OnKeyDownE();
    // 键盘 Q 被按压
    void OnKeyDownQ();
    // 键盘 S 被按压
    void OnKeyDownS();
    // 键盘 W 被按压
    void OnKeyDownW();
    // 键盘 A 被释放
    void OnKeyUpA();
    // 键盘 D 被释放
    void OnKeyUpD();
    // 键盘 E 被释放
    void OnKeyUpE();
    // 键盘 Q 被释放
    void OnKeyUpQ();
    // 键盘 S 被释放
    void OnKeyUpS();
    // 键盘 W 被释放
    void OnKeyUpW();

    // 鼠标拖拽
    void OnMouseDrag(const FVector MouseAxis);
    // 鼠标左键被按压
    void OnMousePressLeft();
    // 鼠标右键被按压
    void OnMousePressRight();
    // 鼠标左键被释放
    void OnMouseReleaseLeft();
    // 鼠标右键被释放
    void OnMouseReleaseRight();
    // 鼠标滚轮
    void OnMouseWheel(float Value);
    
    // 键盘 SpaceBar 被释放，重置视角
    void OnSpaceBarReleased();

    // 视角平移步长(拖拽、缩放)
    float PanStep = -100.f;
    
    // 视角旋转俯仰角
    float Phi = 0.f;

    // 拾取鼠标世界坐标
    bool PickMouseLocation(FVector* HitLocation);

    // 上一次广播的偏航角
    float PrevYaw = 0.f;
    
    // 视角飞行时间
    float Progress = 3.f;
    
    // 视角旋转半径
    float Radius = 1.f;
    
    // 基于鼠标拖拽位移
    void RotateByCamera();
    // 基于目标旋转位移
    void RotateByTarget(const float DeltaTime);
    
    // 飞行初始位置
    FVector SourceLocation;
    // 飞行初始方向
    FRotator SourceRotation;
    
    // 飞行目标位置
    FVector TargetLocation;
    // 飞行目标方向
    FRotator TargetRotation;
    
    // 视角旋转偏航角
    float Theta = 0.f;
    
    // 检测射线
    FVector TraceLine;
    
    // 缩放射线
    FVector ZoomLine;

    // 视野缩放量
    float ZoomValue = 0.f;
};
