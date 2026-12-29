// Controller input, and the scripted check that presses real keys and buttons.
#include "PrimalPawn.h"
#include "PrimalForest.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

// A round dead zone, rescaled to start from zero, so that a light tilt walks
// slowly in any direction. The raw value skips the engine's square one.
static FVector2D ReadStick(const UPlayerInput& Input,FKey Across,FKey Up)
{
    constexpr double Dead=.18, Full=.96;
    const FVector2D Raw(Input.GetRawKeyValue(Across),Input.GetRawKeyValue(Up));
    const double Length=Raw.Size();
    if (Length<=Dead) return FVector2D::ZeroVector;
    return Raw/Length*FMath::Min(1.,(Length-Dead)/(Full-Dead));
}

void APrimalPawn::ReadPad(APlayerController* PC)
{
    Gamepad.Move=Gamepad.Look=FVector2D::ZeroVector;
    Gamepad.Lift=0;
    if (!PC->PlayerInput) return;
    const auto& Input=*PC->PlayerInput;
    Gamepad.Move=ReadStick(Input,EKeys::Gamepad_LeftX,EKeys::Gamepad_LeftY);
    Gamepad.Look=ReadStick(Input,EKeys::Gamepad_RightX,EKeys::Gamepad_RightY);
    Gamepad.Lift=Input.GetRawKeyValue(EKeys::Gamepad_RightTriggerAxis)-Input.GetRawKeyValue(EKeys::Gamepad_LeftTriggerAxis);
    if (FMath::Abs(Gamepad.Lift)<.1) Gamepad.Lift=0;
    // A click of the stick keeps running until the stick is let go.
    if (PC->WasInputKeyJustPressed(EKeys::Gamepad_LeftThumbstick)) Gamepad.Run=!Gamepad.Run;
    if (Gamepad.Move.IsZero()) Gamepad.Run=false;

    // The help on screen follows whichever device was used last.
    static const FKey Buttons[]={EKeys::Gamepad_FaceButton_Bottom,EKeys::Gamepad_FaceButton_Right,EKeys::Gamepad_FaceButton_Left,
        EKeys::Gamepad_FaceButton_Top,EKeys::Gamepad_LeftShoulder,EKeys::Gamepad_RightShoulder,EKeys::Gamepad_LeftTrigger,
        EKeys::Gamepad_RightTrigger,EKeys::Gamepad_LeftThumbstick,EKeys::Gamepad_RightThumbstick,EKeys::Gamepad_Special_Left,
        EKeys::Gamepad_Special_Right,EKeys::Gamepad_DPad_Up,EKeys::Gamepad_DPad_Down,EKeys::Gamepad_DPad_Left,EKeys::Gamepad_DPad_Right};
    bool Used=Gamepad.Move.Size()>.2 || Gamepad.Look.Size()>.2;
    for (const FKey& Button:Buttons) Used|=PC->WasInputKeyJustPressed(Button);
    float X,Y;
    PC->GetInputMouseDelta(X,Y);
    if (Used)
    {
        // Someone who picks up the controller has not seen its buttons yet.
        if (!Gamepad.Met)
        {
            for (int& Seen:UI.Seen) Seen=0;
            UI.HintAge=0;
        }
        Gamepad.Met=Gamepad.Active=true;
    }
    else if (FMath::Abs(X)+FMath::Abs(Y)>1.5 || PC->WasInputKeyJustPressed(EKeys::AnyKey)) Gamepad.Active=false;
}

FIntPoint APrimalPawn::MenuStep(APlayerController* PC,double Dt)
{
    auto Held=[PC](FKey A,FKey B,FKey C)
    {
        int Any=0;
        for (const FKey& Key:{A,B,C}) if (PC->IsInputKeyDown(Key) || PC->WasInputKeyJustPressed(Key)) Any=1;
        return Any;
    };
    FIntPoint Now(Held(EKeys::Right,EKeys::D,EKeys::Gamepad_DPad_Right)-Held(EKeys::Left,EKeys::A,EKeys::Gamepad_DPad_Left),
        Held(EKeys::Down,EKeys::S,EKeys::Gamepad_DPad_Down)-Held(EKeys::Up,EKeys::W,EKeys::Gamepad_DPad_Up));
    if (Now==FIntPoint::ZeroValue && Gamepad.Move.Size()>.5)
    {
        // One direction at a time, so a slanted push does not change a value.
        if (FMath::Abs(Gamepad.Move.Y)>=FMath::Abs(Gamepad.Move.X)) Now.Y=Gamepad.Move.Y>0?-1:1;
        else Now.X=Gamepad.Move.X>0?1:-1;
    }
    if (Now!=Gamepad.Step)
    {
        Gamepad.Step=Now;
        Gamepad.Wait=.42;
        return Now;
    }
    Gamepad.Wait-=Dt;
    if (Now==FIntPoint::ZeroValue || Gamepad.Wait>0) return FIntPoint::ZeroValue;
    Gamepad.Wait=.11;
    return Now;
}

#if !UE_BUILD_SHIPPING
// -InputStudy plays through the menus and a short walk with simulated key and
// button events, which take the same way in as those of the hardware.
void APrimalPawn::InputStudy(APlayerController* PC)
{
    const int Now=++UI.StudyFrame;
    auto Test=[&](bool Ok,const TCHAR* Name)
    {
        UE_LOG(LogTemp,Display,TEXT("PRIMAL %s %s"),Ok?TEXT("PASS"):TEXT("FAIL"),Name);
        if (!Ok) ++Failures;
    };
    auto Send=[PC](FKey Key,EInputEvent Event,float Amount) { PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Event,Amount,Event==IE_Axis?1:-1)); };
    using FCheck=TFunction<bool()>;
    struct FAct { const TCHAR* Name; FKey Key; float Tilt; int Frames; FCheck Check; bool Picture=false; };
    // Buttons are held for three frames. A tilt lasts for the whole act.
    static FVector From=FVector::ZeroVector;
    static double Slow=0, View0=0;
    const auto Moving=[this]{ return Speed.Size2D(); };
    const FAct Acts[]={
        {TEXT("keys: down selects"),EKeys::Down,0,20,[&]{ return UI.Selected==1 && !Gamepad.Active; }},
        {TEXT("keys: up selects"),EKeys::Up,0,20,[&]{ return UI.Selected==0; }},
        {TEXT("pad: down selects and shows its buttons"),EKeys::Gamepad_DPad_Down,0,40,[&]{ return UI.Selected==1 && Gamepad.Active; },true},
        {TEXT("pad: A opens the chimps"),EKeys::Gamepad_FaceButton_Bottom,0,30,[&]{ return UI.Page==EPrimalPage::Chimp; }},
        {TEXT("pad: B goes back"),EKeys::Gamepad_FaceButton_Right,0,30,[&]{ return UI.Page==EPrimalPage::Title && UI.Selected==1; }},
        {TEXT("pad: stick selects once per push"),EKeys::Gamepad_LeftY,-1,12,[&]{ return UI.Selected==2; }},
        {TEXT("pad: stick again"),EKeys::Gamepad_LeftY,-1,12,[&]{ return UI.Selected==3; }},
        {TEXT("pad: A opens the settings"),EKeys::Gamepad_FaceButton_Bottom,0,30,[&]{ return UI.Page==EPrimalPage::Settings; }},
        {TEXT("pad: right changes the look"),EKeys::Gamepad_DPad_Right,0,40,[&]{ return LookIndex==2; },true},
        {TEXT("pad: left changes it back"),EKeys::Gamepad_DPad_Left,0,30,[&]{ return LookIndex==1; }},
        {TEXT("pad: B leaves the settings"),EKeys::Gamepad_FaceButton_Right,0,30,[&]{ return UI.Page==EPrimalPage::Title; }},
        {TEXT("pad: down to controls"),EKeys::Gamepad_DPad_Down,0,20,[&]{ return UI.Selected==4; }},
        {TEXT("pad: controls page"),EKeys::Gamepad_FaceButton_Bottom,0,40,[&]{ return UI.Page==EPrimalPage::Controls; },true},
        {TEXT("pad: back again"),EKeys::Gamepad_FaceButton_Right,0,20,[&]{ return UI.Page==EPrimalPage::Title && Menu; }},
        {TEXT("keys: W moves up"),EKeys::W,0,20,[&]{ return UI.Selected==3 && !Gamepad.Active; }},
        {TEXT("keys: up"),EKeys::Up,0,20,[&]{ return UI.Selected==2; }},
        {TEXT("keys: up again"),EKeys::Up,0,20,[&]{ return UI.Selected==1; }},
        {TEXT("keys: to play"),EKeys::Up,0,20,[&]{ return UI.Selected==0; }},
        {TEXT("keys: enter plays"),EKeys::Enter,0,60,[&]{ From=Pos; return !Menu; }},
        {TEXT("pad: a light tilt walks slowly"),EKeys::Gamepad_LeftY,.45f,90,[&]{ Slow=Moving(); return Slow>20 && (Pos-From).X>15; },true},
        {TEXT("pad: a full tilt walks faster"),EKeys::Gamepad_LeftY,1,90,[&]{ return Moving()>Slow*1.5; }},
        {TEXT("pad: letting go stops"),EKeys::Gamepad_LeftY,.05f,120,[&]{ View0=Yaw; return Moving()<12; }},
        {TEXT("pad: right stick turns the view"),EKeys::Gamepad_RightX,1,30,[&]{ Slow=Pitch; return Yaw>View0+20; }},
        {TEXT("pad: right stick up raises the camera"),EKeys::Gamepad_RightY,1,30,[&]{ return UI.InvertStick?Pitch<Slow-10:Pitch>Slow+10; }},
        {TEXT("pad: A jumps"),EKeys::Gamepad_FaceButton_Bottom,0,8,[&]{ return Airborne(); }},
        {TEXT("pad: landing"),EKeys::Gamepad_RightX,0,90,[&]{ return !Airborne(); }},
        {TEXT("pad: menu button pauses"),EKeys::Gamepad_Special_Right,0,40,[&]{ return Menu && UI.Page==EPrimalPage::Pause; }},
        {TEXT("pad: menu button resumes"),EKeys::Gamepad_Special_Right,0,30,[&]{ return !Menu; }},
        {TEXT("pad: view button opens photo mode"),EKeys::Gamepad_Special_Left,0,40,[&]{ return Photo; },true},
        {TEXT("pad: B leaves photo mode"),EKeys::Gamepad_FaceButton_Right,0,30,[&]{ return !Photo && !Menu; }},
        {TEXT("keys: escape pauses"),EKeys::Escape,0,40,[&]{ return Menu && !Gamepad.Active; }},
        {TEXT("keys: escape resumes"),EKeys::Escape,0,30,[&]{ return !Menu; }}};
    int At=900;
    for (int I=0;I<int(UE_ARRAY_COUNT(Acts));++I)
    {
        const auto& Act=Acts[I];
        const int F=Now-At;
        At+=Act.Frames;
        if (F<0) return;
        if (F>=Act.Frames) continue;
        const bool Axis=Act.Key.IsAxis1D();
        if (Axis) Send(Act.Key,IE_Axis,F<Act.Frames-4?Act.Tilt:0);
        else if (F==0) Send(Act.Key,IE_Pressed,1);
        else if (F==3) Send(Act.Key,IE_Released,0);
        // Judge a tilt before it is let go.
        if (F==Act.Frames-(Axis?5:1)) Test(Act.Check(),Act.Name);
        if (Act.Picture && F==Act.Frames-8)
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Input%02d.png"),I),true,false);
        return;
    }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL INPUT failures=%d"),Failures);
    FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
}
#endif
