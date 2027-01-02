#pragma once

#include "CoreMinimal.h"

enum class EPrimalPage : uint8 { Title, Pause, Chimp, Settings, Controls };

enum class EPrimalItem : uint8
{
    None,
    Play, Resume, Chimp, Fly, Photo, Settings, Controls, Restart, Leave, Quit, Back,
    Male, Female, Juvenile,
    Look, Graphics, Limit, Screen, Blur, Help, Mouse, Invert, Stick, InvertStick, Volume
};

// How much is drawn while playing. Off is the immersive mode of the design.
enum class EPrimalHelp : uint8 { Always, Needed, Off, Count };

enum class EPrimalHint : uint8 { Ground, Tree, Climb, Rock, Swim, Fly, Limb, Hang, Nest, Count };

struct FPrimalRow
{
    EPrimalItem Item=EPrimalItem::None;
    FString Label, Value;
    // In units of a screen 1080 high.
    FBox2D Box=FBox2D(ForceInit);
    bool Setting=false;
};

// The controller, read once a frame. Sticks have a length of 0 to 1.
struct FPrimalPad
{
    FVector2D Move=FVector2D::ZeroVector, Look=FVector2D::ZeroVector;
    // Right trigger minus left trigger.
    double Lift=0;
    bool Run=false;
    // Used last, and used at all since the game started.
    bool Active=false, Met=false;
    // Repeats a held direction in the menus.
    FIntPoint Step=FIntPoint::ZeroValue;
    double Wait=0;
};

// Everything the menu and the display remember between frames.
struct FPrimalInterface
{
    TSharedPtr<class SPrimalInterface> Widget;
    EPrimalPage Page=EPrimalPage::Pause;
    // The page that sub-pages go back to.
    EPrimalPage Root=EPrimalPage::Pause;
    int Selected=0, RootSelected=0;
    bool Cursor=false;
    FVector2D Pointer=FVector2D(-1,-1);
    double Clock=0, PageAge=1;
    // Fade from black at the start and when the view jumps.
    double Black=0;

    EPrimalHelp Help=EPrimalHelp::Needed;
    int MouseSpeed=100, StickSpeed=100, Volume=100;
    bool InvertMouse=false, InvertStick=false, MotionBlur=true;

    EPrimalHint Hint=EPrimalHint::Count, NextHint=EPrimalHint::Count;
    int Seen[int(EPrimalHint::Count)]={};
    double HintAge=0, HintSettle=0, HintAlpha=0, StaminaAlpha=0, TroopAlpha=0;
    // The place for a nest that the mark on the screen points to.
    int32 NestMark=INDEX_NONE;
    double NestAlpha=0;
    bool PhotoPanel=true;
    double Saved=0;
    int StudyFrame=0;
};
