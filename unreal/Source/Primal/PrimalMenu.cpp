// The start screen, the menus and the display during play. The pawn holds the
// state and handles input. The widget only draws, from the same row layout that
// the mouse is tested against. There are no widget assets to bake.
#include "PrimalMenu.h"
#include "PrimalPawn.h"
#include "PrimalTroop.h"
#include "PrimalForest.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "UnrealClient.h"
#include "Widgets/SLeafWidget.h"

using EItem=EPrimalItem;
using EPage=EPrimalPage;

namespace
{
constexpr float Left=120, RowWidth=760;

FLinearColor Ink(uint8 R,uint8 G,uint8 B,float A=1)
{
    FLinearColor C=FLinearColor::FromSRGBColor(FColor(R,G,B));
    C.A=A;
    return C;
}
const FLinearColor White=Ink(255,255,255), Paper=Ink(241,244,238), Quiet=Ink(196,204,190), Leaf=Ink(185,211,108), Shade=Ink(7,11,8);

// Layout units per screen pixel. Text keeps its share of the screen height,
// and shrinks on a narrow window so that a page always fits.
double Unit(double Width,double Height)
{
    return FMath::Max(.05,FMath::Min(Height/1080.,Width/1700.));
}

struct FKeyHint
{
    TArray<const TCHAR*> Keys;
    const TCHAR* Label;
};
}

class SPrimalInterface : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPrimalInterface) {}
    SLATE_END_ARGS()

    void Construct(const FArguments&,APrimalPawn* InPawn)
    {
        Pawn=InPawn;
        SetCanTick(false);
        SetVisibility(EVisibility::HitTestInvisible);
        const TCHAR* Files[]={TEXT("Medium"),TEXT("Bold"),TEXT("Black")};
        for (int I=0;I<3;++I)
            Faces[I]=MakeShared<FStandaloneCompositeFont>(NAME_None,
                FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir()/FString::Printf(TEXT("Interface/Fonts/AlegreyaSans-%s.ttf"),Files[I])),
                EFontHinting::Default,EFontLoadingPolicy::LazyLoad);
        Cap.OutlineSettings.bUseBrushTransparency=true;
    }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle&,bool) const override
    {
        const APrimalPawn* P=Pawn.Get();
        if (!P || !P->Valley || (P->Review && !P->Menu)) return Layer;
        const auto Size=Geometry.GetLocalSize();
        if (Size.X<2 || Size.Y<2) return Layer;
        FBrush D{*this,Geometry,Out,Layer,float(Unit(Size.X,Size.Y))};
        D.W=Size.X/D.K;
        D.H=Size.Y/D.K;
        if (P->Menu) PaintMenu(*P,D);
        else if (P->Photo) PaintPhoto(*P,D);
        else
        {
            PaintPlay(*P,D);
            if (P->Troop) PaintTroop(*P->Troop,D);
        }
        D.A=1;
        if (P->UI.Black>0)
        {
            // Above the text, which sits two layers up.
            D.Layer+=3;
            D.Box(0,0,D.W,D.H,FLinearColor(0,0,0,FMath::Min(1.,P->UI.Black)));
        }
        return D.Layer+3;
    }

private:
    TWeakObjectPtr<APrimalPawn> Pawn;
    TSharedPtr<const FCompositeFont> Faces[3];
    FSlateColorBrush Solid=FSlateColorBrush(FLinearColor::White);
    FSlateRoundedBoxBrush Cap=FSlateRoundedBoxBrush(FLinearColor::White,6.f,FLinearColor(.72f,.76f,.70f,1),1.5f);

    enum EFace { Medium, Bold, Black };

    // Draws in layout units, with one alpha for everything.
    struct FBrush
    {
        const SPrimalInterface& Owner;
        const FGeometry& Geometry;
        FSlateWindowElementList& Out;
        int32 Layer;
        float K;
        float W=0,H=0,A=1;

        FPaintGeometry At(float X,float Y,float Wide,float High) const
        {
            return Geometry.ToPaintGeometry(FVector2f(Wide,High),FSlateLayoutTransform(K,FVector2f(X*K,Y*K)));
        }
        FLinearColor Fade(FLinearColor C) const { C.A*=A; return C; }
        void Box(float X,float Y,float Wide,float High,FLinearColor C) const
        {
            FSlateDrawElement::MakeBox(Out,Layer,At(X,Y,Wide,High),&Owner.Solid,ESlateDrawEffect::None,Fade(C));
        }
        FSlateFontInfo Font(EFace Face,float Pixels,float Edge=0) const
        {
            FSlateFontInfo Info(Owner.Faces[Face],Pixels*.75f);
            if (Edge>0)
            {
                Info.OutlineSettings.OutlineSize=FMath::RoundToInt(Edge);
                Info.OutlineSettings.OutlineColor=Fade(Ink(7,11,8,.5f));
            }
            return Info;
        }
        FVector2f Measure(const FString& Words,EFace Face,float Pixels) const
        {
            const auto S=FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Words,Font(Face,Pixels),1.f);
            return FVector2f(S.X,S.Y);
        }
        // Centred on Y. Align is 0 for left, .5 for centred, 1 for right.
        float Text(const FString& Words,float X,float Y,EFace Face,float Pixels,FLinearColor C,float Align=0,float Edge=0) const
        {
            const FVector2f S=Measure(Words,Face,Pixels);
            FSlateDrawElement::MakeText(Out,Layer+2,At(X-Align*S.X,Y-S.Y*.5f,S.X,S.Y),Words,Font(Face,Pixels,Edge),ESlateDrawEffect::None,Fade(C));
            return S.X;
        }
        float KeyWidth(const TCHAR* Name) const { return FMath::Max(42.f,Measure(Name,Bold,24).X+24); }
        float Key(const TCHAR* Name,float X,float Y) const
        {
            const float Wide=KeyWidth(Name);
            FSlateDrawElement::MakeBox(Out,Layer+1,At(X,Y-21,Wide,42),&Owner.Cap,ESlateDrawEffect::None,Fade(Ink(7,11,8,.66f)));
            Text(Name,X+Wide*.5f,Y,Bold,24,Paper,.5f);
            return Wide;
        }
        float HintWidth(const FKeyHint& Each,float Pixels=27) const
        {
            float Wide=Measure(Each.Label,Medium,Pixels).X+4;
            for (const TCHAR* Name:Each.Keys) Wide+=KeyWidth(Name)+8;
            return Wide;
        }
        float Hint(const FKeyHint& Each,float X,float Y,float Edge=0,float Pixels=27) const
        {
            const float Start=X;
            for (const TCHAR* Name:Each.Keys) X+=Key(Name,X,Y)+8;
            X+=4+Text(Each.Label,X+4,Y,Medium,Pixels,Paper,0,Edge);
            return X-Start;
        }
        void Hints(const TArray<FKeyHint>& List,float X,float Y,float Align,float Edge) const
        {
            float Wide=-36;
            for (const auto& Each:List) Wide+=HintWidth(Each)+36;
            X-=Wide*Align;
            for (const auto& Each:List) X+=Hint(Each,X,Y,Edge)+36;
        }
        // Dark behind the text as far as Edge, a share of the width, then clear.
        void Scrim(float Edge) const
        {
            const TPair<float,float> Points[]={{0,.93f},{Edge,.78f},{Edge+.16f,.38f},{Edge+.38f,0},{FMath::Max(1.f,Edge+.4f),0}};
            TArray<FSlateGradientStop> Stops;
            for (const auto& Point:Points)
                Stops.Emplace(FVector2D(Point.Key*W,0),Fade(Ink(7,11,8,Point.Value)));
            FSlateDrawElement::MakeGradient(Out,Layer,At(0,0,W,H),Stops,Orient_Vertical,ESlateDrawEffect::None);
        }
    };

    static void PaintMenu(const APrimalPawn& P,FBrush& D)
    {
        const auto& UI=P.UI;
        const bool Wide=UI.Page==EPage::Controls;
        D.Scrim(Wide?.92f:UI.Page==EPage::Settings?(Left+RowWidth)/D.W:.25f);
        ++D.Layer;
        D.A=FMath::SmoothStep(0.,.16,UI.PageAge);
        if (UI.Page==EPage::Title)
        {
            D.Text(TEXT("Primal"),Left-6,222,Black,164,White);
            D.Text(TEXT("Kibale forest, Uganda"),Left,330,Medium,31,Quiet);
        }
        else
        {
            const TCHAR* Names[]={TEXT(""),TEXT("Paused"),TEXT("Choose your chimp"),TEXT("Settings"),TEXT("Controls")};
            D.Text(Names[int(UI.Page)],Left-2,Wide?120:170,Black,76,White);
        }
        TArray<FPrimalRow> Rows;
        P.MenuRows(Rows);
        for (int I=0;I<Rows.Num();++I)
        {
            const auto& Row=Rows[I];
            const bool On=I==UI.Selected;
            const FVector2D Min=Row.Box.Min, Span=Row.Box.GetSize();
            const float X=Min.X, Y=Min.Y+Span.Y*.5;
            if (On)
            {
                D.Box(X,Min.Y+3,Row.Setting?Span.X:5,Span.Y-6,Row.Setting?Ink(240,246,232,.11f):Leaf);
                D.Box(X,Min.Y+3,5,Span.Y-6,Leaf);
            }
            if (!Row.Setting)
            {
                D.Text(Row.Label,X+24,Y,On?Bold:Medium,42,On?White:Quiet);
                if (!Row.Value.IsEmpty()) D.Text(Row.Value,X+Span.X,Y,Medium,27,Leaf,1);
                continue;
            }
            D.Text(Row.Label,X+24,Y,Medium,31,On?White:Quiet);
            const float Middle=X+Span.X-190;
            D.Text(Row.Value,Middle,Y,On?Bold:Medium,31,On?White:Paper,.5f);
            D.Text(TEXT("\x25C0"),Middle-160,Y,Medium,38,On?Leaf:Quiet,.5f);
            D.Text(TEXT("\x25B6"),Middle+160,Y,Medium,38,On?Leaf:Quiet,.5f);
        }
        if (UI.Page==EPage::Settings || UI.Page==EPage::Chimp)
        {
            const FString Note=P.MenuNote(Rows.IsValidIndex(UI.Selected)?Rows[UI.Selected].Item:EItem::None);
            const float Y=(Rows.Num()?Rows.Last().Box.Max.Y:300)+50;
            D.Text(Note,Left+24,Y,Medium,27,Quiet);
        }
        if (Wide) PaintControls(P.Gamepad.Active,D);
        TArray<FKeyHint> Foot;
        const bool Pad=P.Gamepad.Active;
        const bool Settings=UI.Page==EPage::Settings;
        if (Settings) Foot.Add(Pad?FKeyHint{{TEXT("D-pad \x2190 \x2192")},TEXT("Change")}:FKeyHint{{TEXT("\x2190"),TEXT("\x2192")},TEXT("Change")});
        if (!Wide) Foot.Add(Pad?FKeyHint{{TEXT("D-pad \x2191 \x2193")},TEXT("Choose")}:FKeyHint{{TEXT("\x2191"),TEXT("\x2193")},TEXT("Choose")});
        if (!Settings && !Wide) Foot.Add({{Pad?TEXT("A"):TEXT("Enter")},TEXT("Select")});
        if (UI.Page!=EPage::Title) Foot.Add({{Pad?TEXT("B"):TEXT("Esc")},UI.Page==EPage::Pause?TEXT("Resume"):TEXT("Back")});
        if (Wide && !Pad) D.Text(TEXT("Press a button on a controller to see its controls here."),D.W-120,D.H-76,Medium,27,Quiet,1);
        D.Hints(Foot,Left+24,D.H-76,0,0);
    }

    static void PaintControls(bool Pad,FBrush& D)
    {
        struct FGroup { const TCHAR* Name; TArray<FKeyHint> Keys; };
        static const TArray<FGroup> Keyboard[3]={
            {
                {TEXT("On the ground"),{{{TEXT("W"),TEXT("A"),TEXT("S"),TEXT("D")},TEXT("Move")},{{TEXT("Shift")},TEXT("Sprint")},{{TEXT("Ctrl")},TEXT("Walk slowly")},
                    {{TEXT("Space")},TEXT("Jump")},{{TEXT("Mouse")},TEXT("Look around")},{{TEXT("Wheel")},TEXT("Closer or further")}}},
                {TEXT("In a tree"),{{{TEXT("W")},TEXT("Walk into a trunk to climb it")},{{TEXT("W"),TEXT("S")},TEXT("Up and down")},
                    {{TEXT("A"),TEXT("D")},TEXT("Around the trunk")},{{TEXT("Shift")},TEXT("Climb faster")},{{TEXT("Space")},TEXT("Leap where you point")}}}
            },{
                {TEXT("Any time"),{{{TEXT("T")},TEXT("Change the look")},{{TEXT("F6")},TEXT("Photo mode")},{{TEXT("F9")},TEXT("Fly over the forest")},
                    {{TEXT("F11")},TEXT("Full screen")},{{TEXT("Esc")},TEXT("Menu")}}},
                {TEXT("On a limb"),{{{TEXT("Space")},TEXT("Leap where you point")},{{TEXT("E")},TEXT("Hang below, or climb up again")},{{TEXT("W"),TEXT("S")},TEXT("Swing hand over hand")},
                    {{TEXT("Shift")},TEXT("Swing faster")},{{TEXT("Space")},TEXT("Let go, hold it to catch the next limb")},{{TEXT("F")},TEXT("Build a nest where young branches grow")}}}
            },{
                {TEXT("Photo mode"),{{{TEXT("W"),TEXT("A"),TEXT("S"),TEXT("D")},TEXT("Move the camera")},{{TEXT("Q"),TEXT("E")},TEXT("Lower and raise")},
                    {{TEXT("Wheel")},TEXT("Zoom the lens")},{{TEXT("1"),TEXT("2"),TEXT("3")},TEXT("85, 135 or 200 mm lens")},
                    {{TEXT("Right mouse")},TEXT("Aim")},{{TEXT("R")},TEXT("Centre again")},{{TEXT("F")},TEXT("Focus on or off")},{{TEXT("V")},TEXT("Background blur")},
                    {{TEXT("Z"),TEXT("X")},TEXT("Darker or brighter")},{{TEXT("H")},TEXT("Hide the display")},{{TEXT("F7")},TEXT("Take photo")}}}
            }};
        static const TArray<FGroup> Controller[3]={
            {
                {TEXT("On the ground"),{{{TEXT("Left stick")},TEXT("Move, faster with more tilt")},{{TEXT("RT")},TEXT("Sprint")},
                    {{TEXT("Left stick click")},TEXT("Keep sprinting")},{{TEXT("A")},TEXT("Jump")},{{TEXT("Right stick")},TEXT("Look around")},
                    {{TEXT("D-pad \x2191 \x2193")},TEXT("Closer or further")}}},
                {TEXT("In a tree"),{{{TEXT("Left stick")},TEXT("Walk into a trunk, then climb")},{{TEXT("RT")},TEXT("Climb faster")},{{TEXT("A")},TEXT("Leap where you point")}}}
            },{
                {TEXT("Any time"),{{{TEXT("Y")},TEXT("Change the look")},{{TEXT("View")},TEXT("Photo mode")},{{TEXT("D-pad \x2190")},TEXT("Fly over the forest")},
                    {{TEXT("LB")},TEXT("Hold to call, groom, share or threaten")},{{TEXT("Menu")},TEXT("Menu")}}},
                {TEXT("On a limb"),{{{TEXT("A")},TEXT("Leap where you point")},{{TEXT("X")},TEXT("Hang below, or climb up again")},{{TEXT("Left stick")},TEXT("Swing hand over hand")},
                    {{TEXT("RT")},TEXT("Swing faster")},{{TEXT("A")},TEXT("Let go, hold it to catch the next limb")},{{TEXT("B")},TEXT("Build a nest where young branches grow")}}}
            },{
                {TEXT("Photo mode"),{{{TEXT("Left stick")},TEXT("Move the camera")},{{TEXT("LT"),TEXT("RT")},TEXT("Lower and raise")},
                    {{TEXT("Right stick")},TEXT("Look around")},{{TEXT("LB")},TEXT("Hold to aim")},{{TEXT("D-pad \x2191 \x2193")},TEXT("Zoom the lens")},
                    {{TEXT("D-pad \x2190 \x2192")},TEXT("Darker or brighter")},{{TEXT("X")},TEXT("Focus on or off")},{{TEXT("Y")},TEXT("Background blur")},
                    {{TEXT("RB")},TEXT("Change the look")},{{TEXT("Right stick click")},TEXT("Centre again")},{{TEXT("Left stick click")},TEXT("Hide the display")},
                    {{TEXT("A")},TEXT("Take photo")}}}
            }};
        const auto& Columns=Pad?Controller:Keyboard;
        for (int C=0;C<3;++C)
        {
            const float X=Left+C*FMath::Min(590.f,(D.W-160)/3);
            float Y=214;
            for (const auto& Group:Columns[C])
            {
                D.Text(Group.Name,X,Y,Bold,31,Leaf);
                Y+=52;
                for (const auto& Each:Group.Keys) { D.Hint(Each,X,Y); Y+=51; }
                Y+=24;
            }
        }
    }

    static void PaintPhoto(const APrimalPawn& P,FBrush& D)
    {
        const auto& UI=P.UI;
        if (UI.Saved>0)
        {
            D.A=FMath::Min(1.,UI.Saved*2);
            D.Text(TEXT("Photo saved"),D.W*.5f,70,Bold,32,White,.5f,2);
        }
        if (!UI.PhotoPanel) return;
        D.A=1;
        D.Text(P.PhotoSettings(),72,D.H-124,Bold,34,White,0,2);
        const TArray<FKeyHint> Buttons={{{TEXT("A")},TEXT("Take photo")},{{TEXT("X")},TEXT("Focus")},{{TEXT("Y")},TEXT("Blur")},
            {{TEXT("D-pad \x2190 \x2192")},TEXT("Brightness")},{{TEXT("RB")},TEXT("Look")},{{TEXT("Left stick click")},TEXT("Hide this")},{{TEXT("B")},TEXT("Leave")}};
        const TArray<FKeyHint> Keys={{{TEXT("F7")},TEXT("Take photo")},{{TEXT("F")},TEXT("Focus")},{{TEXT("V")},TEXT("Blur")},
            {{TEXT("Z"),TEXT("X")},TEXT("Brightness")},{{TEXT("T")},TEXT("Look")},{{TEXT("H")},TEXT("Hide this")},{{TEXT("F6")},TEXT("Leave")}};
        D.Hints(P.Gamepad.Active?Buttons:Keys,72,D.H-68,0,2);
    }

    #include "PrimalTroopPanel.inl"
    // A small mark over the next place for a nest. It waits at the edge of the
    // screen when the place is out of view.
    static void PaintNestMark(const APrimalPawn& P,FBrush& D)
    {
        // Not beside what LB shows.
        D.A=P.UI.NestAlpha*(1-P.UI.TroopAlpha);
        if (D.A<=.01 || !P.Valley->Nests.IsValidIndex(P.UI.NestMark)) return;
        const FVector Place=P.Valley->Nests[P.UI.NestMark].Frame.GetLocation();
        const FVector Seen=P.View->GetComponentTransform().InverseTransformPosition(Place+FVector(0,0,45));
        const double Lens=D.W*.5/FMath::Tan(FMath::DegreesToRadians(P.View->FieldOfView*.5));
        const double Ahead=FMath::Max(1.,FMath::Abs(Seen.X));
        FVector2D At(Seen.Y/Ahead*Lens,-Seen.Z/Ahead*Lens);
        const FVector2D Edge(D.W*.5-190,D.H*.5-170);
        const double Over=FMath::Max(FMath::Abs(At.X)/Edge.X,FMath::Abs(At.Y)/Edge.Y);
        // Behind the camera it always sits at the edge.
        if (Over>1. || Seen.X<=0.) At/=FMath::Max(Over,.001);
        const float X=D.W*.5f+At.X, Y=D.H*.5f+At.Y;
        FSlateDrawElement::MakeBox(D.Out,D.Layer+1,D.At(X-9,Y-9,18,18),&D.Owner.Cap,ESlateDrawEffect::None,D.Fade(Leaf));
        D.Text(FString::Printf(TEXT("Nest place  %d m"),FMath::RoundToInt32(FVector::Dist(Place,P.Pos)*.01)),X,Y+30,Bold,27,Paper,.5f,2);
    }

    static void PaintPlay(const APrimalPawn& P,FBrush& D)
    {
        const auto& UI=P.UI;
        PaintNestMark(P,D);
        const float Line=D.H-68;
        if (P.LookShown>0)
        {
            D.A=FMath::Min(1.,P.LookShown*2);
            D.Text(FPrimalLook::Name(P.LookIndex),D.W*.5f,D.H-150,Bold,36,White,.5f,2);
        }
        if (UI.StaminaAlpha>.01)
        {
            D.A=UI.StaminaAlpha;
            const bool Out=P.OutOfBreath();
            D.Text(Out?TEXT("Out of breath"):TEXT("Stamina"),72,Line-14,Medium,27,Paper,0,2);
            D.Box(71,Line+7,302,10,Ink(7,11,8,.62f));
            ++D.Layer;
            D.Box(72,Line+8,300*FMath::Clamp(P.Energy,0.,1.),8,Out?Ink(226,128,92):Paper);
        }
        if (UI.HintAlpha<=.01) return;
        D.A=UI.HintAlpha;
        TArray<FKeyHint> Keys;
        if (P.Gamepad.Active) switch (UI.Hint)
        {
        case EPrimalHint::Ground: Keys={{{TEXT("Left stick")},TEXT("Move")},{{TEXT("RT")},TEXT("Sprint")},{{TEXT("A")},TEXT("Jump")},{{TEXT("Menu")},TEXT("Menu")}}; break;
        case EPrimalHint::Tree: Keys={{{TEXT("Left stick")},TEXT("Walk into the trunk to climb")}}; break;
        case EPrimalHint::Climb: Keys={{{TEXT("Left stick")},TEXT("Climb")},{{TEXT("RT")},TEXT("Faster")},{{TEXT("A")},TEXT("Leap where you point")}}; break;
        case EPrimalHint::Rock: Keys={{{TEXT("Left stick")},TEXT("Climb")},{{TEXT("A")},TEXT("Push off")}}; break;
        case EPrimalHint::Swim: Keys={{{TEXT("Left stick")},TEXT("Swim")}}; break;
        case EPrimalHint::Nest: Keys={{{TEXT("B")},P.NestReady()?TEXT("Rest in your nest"):TEXT("Build a nest")},{{TEXT("A")},TEXT("Leap where you point")}}; break;
        case EPrimalHint::Fly: Keys={{{TEXT("D-pad \x2190")},TEXT("Back to your chimp")}}; break;
        case EPrimalHint::Limb: Keys={{{TEXT("Left stick")},TEXT("Walk along")},{{TEXT("X")},TEXT("Hang below")},{{TEXT("A")},TEXT("Leap where you point")}}; break;
        case EPrimalHint::Hang: Keys={{{TEXT("Left stick")},TEXT("Swing along")},{{TEXT("RT")},TEXT("Faster")},{{TEXT("A")},TEXT("Let go")},{{TEXT("X")},TEXT("Climb up")}}; break;
        default: return;
        }
        else switch (UI.Hint)
        {
        case EPrimalHint::Ground: Keys={{{TEXT("W"),TEXT("A"),TEXT("S"),TEXT("D")},TEXT("Move")},{{TEXT("Shift")},TEXT("Sprint")},{{TEXT("Space")},TEXT("Jump")},{{TEXT("Esc")},TEXT("Menu")}}; break;
        case EPrimalHint::Tree: Keys={{{TEXT("W")},TEXT("Walk into the trunk to climb")}}; break;
        case EPrimalHint::Climb: Keys={{{TEXT("W"),TEXT("S")},TEXT("Climb")},{{TEXT("A"),TEXT("D")},TEXT("Around the trunk")},{{TEXT("Shift")},TEXT("Faster")},{{TEXT("Space")},TEXT("Leap where you point")}}; break;
        case EPrimalHint::Rock: Keys={{{TEXT("W"),TEXT("S")},TEXT("Climb")},{{TEXT("A"),TEXT("D")},TEXT("Sideways")},{{TEXT("Space")},TEXT("Push off")}}; break;
        case EPrimalHint::Swim: Keys={{{TEXT("W"),TEXT("A"),TEXT("S"),TEXT("D")},TEXT("Swim")}}; break;
        case EPrimalHint::Nest: Keys={{{TEXT("F")},P.NestReady()?TEXT("Rest in your nest"):TEXT("Build a nest")},{{TEXT("Space")},TEXT("Leap where you point")}}; break;
        case EPrimalHint::Fly: Keys={{{TEXT("F9")},TEXT("Back to your chimp")}}; break;
        case EPrimalHint::Limb: Keys={{{TEXT("W"),TEXT("S")},TEXT("Walk along")},{{TEXT("E")},TEXT("Hang below")},{{TEXT("Space")},TEXT("Leap where you point")}}; break;
        case EPrimalHint::Hang: Keys={{{TEXT("W"),TEXT("S")},TEXT("Swing along")},{{TEXT("Shift")},TEXT("Faster")},{{TEXT("Space")},TEXT("Let go")},{{TEXT("E")},TEXT("Climb up")}}; break;
        default: return;
        }
        D.Hints(Keys,D.W-72,Line,1,2);
    }
};

void APrimalPawn::MenuRows(TArray<FPrimalRow>& Rows) const
{
    Rows.Reset();
    float Y=0;
    auto Add=[&](EItem Item,const TCHAR* Label,const FString& Value=FString())
    {
        const bool Setting=Item>=EItem::Look;
        const float High=Setting?58:68;
        auto& Row=Rows.AddDefaulted_GetRef();
        Row.Item=Item;
        Row.Label=Label;
        Row.Value=Value;
        Row.Setting=Setting;
        Row.Box=FBox2D(FVector2D(Left,Y),FVector2D(Left+(Setting?RowWidth:520),Y+High));
        Y+=High;
    };
    switch (UI.Page)
    {
    case EPage::Title:
        Y=432;
        Add(EItem::Play,TEXT("Play"));
        if (Western()) Add(EItem::Chimp,TEXT("Choose your chimp"));
        Add(EItem::Fly,TEXT("Fly over the forest"));
        Add(EItem::Settings,TEXT("Settings"));
        Add(EItem::Controls,TEXT("Controls"));
        Add(EItem::Quit,TEXT("Quit"));
        break;
    case EPage::Pause:
        Y=264;
        Add(EItem::Resume,TEXT("Resume"));
        Add(EItem::Photo,TEXT("Photo mode"));
        if (Western()) Add(EItem::Chimp,TEXT("Choose your chimp"));
        Add(EItem::Settings,TEXT("Settings"));
        Add(EItem::Controls,TEXT("Controls"));
        Add(EItem::Restart,TEXT("Start again at the river"));
        Add(EItem::Leave,TEXT("Quit to start screen"));
        break;
    case EPage::Chimp:
    {
        Y=264;
        const TCHAR* Names[]={TEXT("Male"),TEXT("Female"),TEXT("Juvenile")};
        for (int I=0;I<3;++I)
            Add(EItem(int(EItem::Male)+I),Names[I],ChimpIndex==I?TEXT("Your chimp"):TEXT(""));
        break;
    }
    case EPage::Settings:
        Y=238;
        Add(EItem::Look,TEXT("Look"),FPrimalLook::Name(LookIndex));
        if (!GIsEditor)
        {
            Add(EItem::Graphics,TEXT("Graphics quality"),GraphicsName());
            Add(EItem::Limit,TEXT("Frame limit"),PlayLimit?FString::Printf(TEXT("%d fps"),PlayLimit):TEXT("No limit"));
            const auto* Port=GetWorld()->GetGameViewport();
            Add(EItem::Screen,TEXT("Full screen"),Port && Port->IsFullScreenViewport()?TEXT("On"):TEXT("Off"));
        }
        Add(EItem::Blur,TEXT("Motion blur"),UI.MotionBlur?TEXT("On"):TEXT("Off"));
        Add(EItem::Volume,TEXT("Sound"),UI.Volume?FString::Printf(TEXT("%d%%"),UI.Volume):TEXT("Off"));
        Y+=14;
        {
            const TCHAR* Names[]={TEXT("Always"),TEXT("When needed"),TEXT("Off")};
            Add(EItem::Help,TEXT("On-screen help"),Names[int(UI.Help)]);
        }
        Add(EItem::Mouse,TEXT("Mouse speed"),FString::Printf(TEXT("%d%%"),UI.MouseSpeed));
        Add(EItem::Invert,TEXT("Invert mouse"),UI.InvertMouse?TEXT("On"):TEXT("Off"));
        Add(EItem::Stick,TEXT("Controller stick speed"),FString::Printf(TEXT("%d%%"),UI.StickSpeed));
        Add(EItem::InvertStick,TEXT("Invert controller"),UI.InvertStick?TEXT("On"):TEXT("Off"));
        break;
    case EPage::Controls: break;
    }
}

FString APrimalPawn::MenuNote(EPrimalItem Item) const
{
    switch (Item)
    {
    case EItem::Male: return TEXT("Fully grown, and the largest of the three.");
    case EItem::Female: return TEXT("Fully grown, a little smaller than the male.");
    case EItem::Juvenile: return TEXT("Young and small. Runs slower and swims sooner.");
    case EItem::Look:
    {
        const TCHAR* Notes[FPrimalLook::Count]={TEXT("The forest as it is, sharp and clear."),TEXT("Like a wildlife film, focused on your chimp."),
            TEXT("Darker and moodier, with film grain."),TEXT("Low sun through thick morning mist."),TEXT("An overcast day with steady rain.")};
        return Notes[FMath::Clamp(LookIndex,0,FPrimalLook::Count-1)];
    }
    case EItem::Graphics: return TEXT("If the game feels slow, choose Balanced.");
    case EItem::Limit: return TEXT("A lower limit keeps the PC cooler and quieter.");
    case EItem::Screen: return TEXT("F11 does the same at any time.");
    case EItem::Blur: return TEXT("Softens fast movement, in looks that use it.");
    case EItem::Volume: return TEXT("How loud the forest and the chimps are.");
    case EItem::Help: return UI.Help==EPrimalHelp::Off?TEXT("Nothing on screen but the forest."):
        UI.Help==EPrimalHelp::Always?TEXT("The keys you can use stay on screen."):TEXT("The keys appear when something is new, then fade.");
    case EItem::Mouse: return TEXT("How fast the mouse turns the view.");
    case EItem::Stick: return TEXT("How fast the right stick turns the view.");
    case EItem::Invert: return TEXT("Swaps looking up and down with the mouse.");
    case EItem::InvertStick: return TEXT("Swaps looking up and down with the right stick.");
    default: return FString();
    }
}

void APrimalPawn::LoadSettings()
{
    const TCHAR* Section=TEXT("Primal.Settings");
    auto Read=[&](const TCHAR* Key,int Low,int High,int Value)
    {
        GConfig->GetInt(Section,Key,Value,GGameUserSettingsIni);
        return FMath::Clamp(Value,Low,High);
    };
    LookIndex=Read(TEXT("Look"),0,FPrimalLook::Count-1,LookIndex);
    Graphics=EPrimalGraphics(Read(TEXT("Graphics"),0,2,int(Graphics)));
    PlayLimit=Read(TEXT("FrameLimit"),0,1000,PlayLimit);
    UI.Help=EPrimalHelp(Read(TEXT("Help"),0,int(EPrimalHelp::Count)-1,int(UI.Help)));
    UI.MouseSpeed=Read(TEXT("MouseSpeed"),20,300,UI.MouseSpeed);
    UI.Volume=Read(TEXT("Volume"),0,100,UI.Volume);
    UI.StickSpeed=Read(TEXT("StickSpeed"),20,300,UI.StickSpeed);
    // New names: the old InvertMouse covered both devices and was switched on
    // to make up for the direction the stick had then.
    UI.InvertMouse=Read(TEXT("InvertMouseLook"),0,1,UI.InvertMouse)!=0;
    UI.InvertStick=Read(TEXT("InvertStickLook"),0,1,UI.InvertStick)!=0;
    UI.MotionBlur=Read(TEXT("MotionBlur"),0,1,UI.MotionBlur)!=0;
}

void APrimalPawn::SaveSettings() const
{
    if (Review || UI.StudyFrame>0) return;
    const TPair<const TCHAR*,int> Values[]={{TEXT("Look"),LookIndex},{TEXT("Graphics"),int(Graphics)},{TEXT("FrameLimit"),PlayLimit},
        {TEXT("Help"),int(UI.Help)},{TEXT("MouseSpeed"),UI.MouseSpeed},{TEXT("StickSpeed"),UI.StickSpeed},{TEXT("InvertMouseLook"),int(UI.InvertMouse)},{TEXT("InvertStickLook"),int(UI.InvertStick)},{TEXT("MotionBlur"),int(UI.MotionBlur)},{TEXT("Volume"),UI.Volume}};
    for (const auto& Each:Values) GConfig->SetInt(TEXT("Primal.Settings"),Each.Key,Each.Value,GGameUserSettingsIni);
    GConfig->Flush(false,GGameUserSettingsIni);
}

void APrimalPawn::OpenInterface()
{
    auto* Port=GetWorld()->GetGameViewport();
    if (!Port || !FApp::CanEverRender() || !FSlateApplication::IsInitialized()) return;
    UI.Widget=SNew(SPrimalInterface,this);
    Port->AddViewportWidgetContent(UI.Widget.ToSharedRef(),10);
}

void APrimalPawn::EndPlay(const EEndPlayReason::Type Reason)
{
    if (UI.Widget)
        if (auto* Port=GetWorld()->GetGameViewport()) Port->RemoveViewportWidgetContent(UI.Widget.ToSharedRef());
    UI.Widget.Reset();
    if (Troop) { Troop->Stop(); Troop.Reset(); }
    Super::EndPlay(Reason);
}

void APrimalPawn::ShowTitle()
{
    ResetPlayer();
    Menu=true;
    UI.Root=EPage::Title;
    UI.RootSelected=0;
    UI.Black=1.4;
    ShowPage(EPage::Title);
    PortraitCamera(0);
}

void APrimalPawn::ShowPage(EPrimalPage Page)
{
    const bool Portrait=UI.Page==EPage::Chimp && UI.Root==EPage::Pause;
    if (UI.Page==UI.Root) UI.RootSelected=UI.Selected;
    UI.Page=Page;
    UI.PageAge=0;
    UI.Selected=Page==UI.Root?UI.RootSelected:Page==EPage::Chimp?FMath::Max(0,ChimpIndex):0;
    // Hand the view back to the follow camera.
    if (Portrait && Menu && !Fly) Camera(1);
}

void APrimalPawn::ToggleMenu()
{
    if (Photo) { TogglePhoto(); return; }
    if (!Menu)
    {
        Menu=true;
        UI.Page=UI.Root=EPage::Pause;
        UI.Selected=UI.RootSelected=0;
        UI.PageAge=0;
    }
    else if (UI.Page!=UI.Root) ShowPage(UI.Root);
    else if (UI.Root==EPage::Pause) Menu=false;
}

void APrimalPawn::MenuChoose(EPrimalItem Item)
{
    switch (Item)
    {
    case EItem::Play:
        ResetPlayer();
        Menu=false;
        UI.Black=1;
        break;
    case EItem::Resume: Menu=false; break;
    case EItem::Chimp: ShowPage(EPage::Chimp); break;
    case EItem::Settings: ShowPage(EPage::Settings); break;
    case EItem::Controls: ShowPage(EPage::Controls); break;
    case EItem::Fly:
        ResetPlayer();
        Menu=false;
        Fly=true;
        Time=0;
        UI.Black=1;
        break;
    case EItem::Photo:
        Menu=false;
        UI.PhotoPanel=true;
        TogglePhoto();
        break;
    case EItem::Restart:
        ResetPlayer();
        Menu=false;
        UI.Black=1;
        break;
    case EItem::Leave: ShowTitle(); break;
    case EItem::Quit:
        UKismetSystemLibrary::QuitGame(this,Cast<APlayerController>(Controller),EQuitPreference::Quit,false);
        break;
    case EItem::Back: ShowPage(UI.Root); break;
    case EItem::Male:
    case EItem::Female:
    case EItem::Juvenile:
    {
        const int Choice=int(Item)-int(EItem::Male);
        if (Choice==ChimpIndex || !SelectChimp(Choice)) break;
        Animate(0,0);
        Focus=Pos+FVector(0,0,84*BodyScale);
        Boom=Zoom*BodyScale;
        if (!Fly) Camera(0);
        break;
    }
    default: MenuChange(Item,1); break;
    }
}

void APrimalPawn::MenuChange(EPrimalItem Item,int Step)
{
    auto Cycle=[Step](int Value,int Count){ return (Value+Step+Count)%Count; };
    switch (Item)
    {
    case EItem::Look: SetLook(Cycle(LookIndex,FPrimalLook::Count)); LookShown=0; break;
    case EItem::Graphics: Graphics=EPrimalGraphics(Cycle(int(Graphics),3)); ApplyRendering(); break;
    case EItem::Limit:
    {
        const int Limits[]={60,90,120,0};
        int At=0;
        for (int I=0;I<4;++I) if (Limits[I]==PlayLimit) At=I;
        PlayLimit=Limits[Cycle(At,4)];
        GEngine->SetMaxFPS(PlayLimit);
        break;
    }
    case EItem::Screen:
        if (auto* PC=Cast<APlayerController>(Controller)) PC->ConsoleCommand(TEXT("fullscreen"));
        break;
    case EItem::Blur: UI.MotionBlur=!UI.MotionBlur; ApplyLook(); break;
    case EItem::Volume: UI.Volume=FMath::Clamp(UI.Volume+10*Step,0,100); break;
    case EItem::Help: UI.Help=EPrimalHelp(Cycle(int(UI.Help),int(EPrimalHelp::Count))); break;
    case EItem::Mouse: UI.MouseSpeed=FMath::Clamp(UI.MouseSpeed+10*Step,20,300); break;
    case EItem::Stick: UI.StickSpeed=FMath::Clamp(UI.StickSpeed+10*Step,20,300); break;
    case EItem::Invert: UI.InvertMouse=!UI.InvertMouse; break;
    case EItem::InvertStick: UI.InvertStick=!UI.InvertStick; break;
    default: return;
    }
    SaveSettings();
}

void APrimalPawn::TickMenu(APlayerController* PC,double Dt)
{
    auto Press=[PC](FKey Key){ return PC->WasInputKeyJustPressed(Key); };
    if (Press(EKeys::L)) { FigPortrait(); return; }
    if (Press(EKeys::BackSpace) || Press(EKeys::Gamepad_FaceButton_Right))
    {
        // B also resumes, but never leaves the start screen.
        if (UI.Page!=UI.Root) { ShowPage(UI.Root); return; }
        if (UI.Root==EPage::Pause && Press(EKeys::Gamepad_FaceButton_Right)) { Menu=false; return; }
    }
    const FIntPoint Step=MenuStep(PC,Dt);
    TArray<FPrimalRow> Rows;
    MenuRows(Rows);
    if (Rows.Num())
    {
        if (Step.Y) UI.Selected=(UI.Selected+Step.Y+Rows.Num())%Rows.Num();
        UI.Selected=FMath::Clamp(UI.Selected,0,Rows.Num()-1);
        float X,Y;
        int32 Wide,High;
        PC->GetViewportSize(Wide,High);
        int Over=INDEX_NONE;
        FVector2D Point(-1,-1);
        if (!Gamepad.Active && Wide>0 && High>0 && PC->GetMousePosition(X,Y))
        {
            Point=FVector2D(X,Y)/Unit(Wide,High);
            for (int I=0;I<Rows.Num();++I) if (Rows[I].Box.IsInside(Point)) Over=I;
            // A resting mouse must not fight the arrow keys.
            if (Over>=0 && !Point.Equals(UI.Pointer,.5)) UI.Selected=Over;
            UI.Pointer=Point;
        }
        const auto& Row=Rows[UI.Selected];
        const bool Click=Over>=0 && Press(EKeys::LeftMouseButton);
        if (Click)
        {
            const auto Chosen=Rows[Over];
            UI.Selected=Over;
            if (Chosen.Setting) MenuChange(Chosen.Item,Point.X<Chosen.Box.Max.X-190 && Point.X>Chosen.Box.Max.X-390?-1:1);
            else MenuChoose(Chosen.Item);
        }
        else if (Row.Setting && Step.X) MenuChange(Row.Item,Step.X);
        else if (Press(EKeys::Enter) || Press(EKeys::SpaceBar) || Press(EKeys::Gamepad_FaceButton_Bottom)) MenuChoose(Row.Item);
    }
    MenuView(Dt);
}

void APrimalPawn::MenuView(double Dt)
{
    // Only the start screen and the choice of chimp show the animal from the
    // front. A pause elsewhere holds the picture as it was.
    if (!Menu || (UI.Root!=EPage::Title && UI.Page!=EPage::Chimp)) return;
    const bool Standing=!Fly && !Climbing() && !Airborne() && !Hanging() && Mode!=EPrimalMotion::Swim;
    if (!Standing) return;
    Dt=FMath::Min(.1,Dt);
    const int Steps=FMath::Max(1,FMath::CeilToInt(Dt*60));
    for (int I=0;I<Steps;++I) Advance(Dt/Steps,FVector::ZeroVector,false,false);
    PortraitCamera(Dt);
}

void APrimalPawn::PortraitCamera(double Dt)
{
    // Runs the lights, the lens and the exposure. The view is replaced below.
    Camera(Dt);
    float Angle=34, Range=430, Height=78, Zoomed=40;
    const TCHAR* Args=FCommandLine::Get();
    FParse::Value(Args,TEXT("TitleAngle="),Angle);
    FParse::Value(Args,TEXT("TitleRange="),Range);
    FParse::Value(Args,TEXT("TitleHeight="),Height);
    FParse::Value(Args,TEXT("TitleLens="),Zoomed);
    // The young one stands taller for its scale. Give its head more room.
    if (ChimpIndex==2) Range*=1.22f;
    const FVector Target=Pos+FVector(0,0,(ChimpIndex==2?74:62)*BodyScale);
    // A slow drift, as from a camera on a slider.
    const double Turn=Heading+Angle+6.*FMath::Sin(UI.Clock*2.*UE_DOUBLE_PI/52.);
    FVector At=Pos+FRotator(0,Turn,0).Vector()*Range*BodyScale+FVector(0,0,Height*BodyScale);
    for (int I:Nearby)
    {
        const auto& T=Valley->Trees[I];
        const FVector2D Base(T.Base), From(Target), To(At);
        const FVector2D Along=To-From;
        const double S=FMath::Clamp(((Base-From)|Along)/FMath::Max(1.,Along.SizeSquared()),0.,1.);
        if ((From+Along*S-Base).Size()<T.Radius+30) return;
    }
    At.Z=FMath::Max(At.Z,FMath::Max(Valley->HeightAt(At),Valley->River(At))+24.);
    FRotator Aim=(Target-At).Rotation();
    // Leave the left of the picture to the menu.
    Aim.Yaw-=Zoomed*.23;
    View->SetWorldLocationAndRotation(At,Aim);
    View->FieldOfView=Zoomed;
    Focus=Target;
    FollowFocus();
}

FString APrimalPawn::PhotoSettings() const
{
    const int Mm=FMath::RoundToInt(18./FMath::Tan(FMath::DegreesToRadians(PhotoLens*.5)));
    const float Stops=PhotoExposureSteps/3.f;
    return FString::Printf(TEXT("%d mm    %s    Brightness %s%.1f    %s"),Mm,
        PhotoSharp?TEXT("All in focus"):*FString::Printf(TEXT("f/%.1f"),View->PostProcessSettings.DepthOfFieldFstop),
        Stops>0?TEXT("+"):TEXT(""),Stops,FPrimalLook::Name(LookIndex));
}

EPrimalHint APrimalPawn::CurrentHint() const
{
    using EHint=EPrimalHint;
    if (Fly) return EHint::Fly;
    if (Mode==EPrimalMotion::Climb) return EHint::Climb;
    if (Mode==EPrimalMotion::Rock) return EHint::Rock;
    if (Mode==EPrimalMotion::Swim) return EHint::Swim;
    if (Hanging()) return EHint::Hang;
    if (Airborne()) return UI.Hint;
    if (NestAt!=INDEX_NONE) return EHint::Count;
    if (NestNear()!=INDEX_NONE) return EHint::Nest;
    if (LimbUnderfoot!=INDEX_NONE) return EHint::Limb;
    if (Speed.Size2D()<220)
        for (int I:Nearby)
        {
            const auto& T=Valley->Trees[I];
            const FVector Gap=Pos-T.Base;
            if (Gap.Z>-60 && Gap.Z<T.Height-10 && Gap.Size2D()<T.Radius+150) return EHint::Tree;
        }
    return EHint::Ground;
}

void APrimalPawn::TickInterface(APlayerController* PC,double Dt)
{
    UI.Clock+=Dt;
    UI.PageAge+=Dt;
    // A long frame while loading must not skip the fade.
    UI.Black=FMath::Max(0.,UI.Black-FMath::Min(Dt,.05)*1.3);
    UI.Saved=FMath::Max(0.,UI.Saved-Dt);
    PC->SetShowMouseCursor(Menu && !Gamepad.Active);
    if (UI.Cursor!=Menu)
    {
        UI.Cursor=Menu;
        if (Menu)
        {
            FInputModeGameAndUI Input;
            Input.SetHideCursorDuringCapture(false);
            Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
            PC->SetInputMode(Input);
        }
        else PC->SetInputMode(FInputModeGameOnly());
    }
    if (Menu || Photo) return;
    const EPrimalHint Now=CurrentHint();
    if (Now!=UI.NextHint) { UI.NextHint=Now; UI.HintSettle=0; }
    UI.HintSettle+=Dt;
    if (Now!=UI.Hint && UI.HintSettle>.3 && Now!=EPrimalHint::Count)
    {
        UI.Hint=Now;
        UI.HintAge=UI.HintAlpha=0;
        ++UI.Seen[int(Now)];
    }
    UI.HintAge+=Dt;
    const bool Known=UI.Hint==EPrimalHint::Count || (UI.Hint!=EPrimalHint::Fly && UI.Hint!=EPrimalHint::Nest && UI.Seen[int(UI.Hint)]>2);
    const bool Hint=NestAt!=INDEX_NONE?false:UI.Help==EPrimalHelp::Always || (UI.Help==EPrimalHelp::Needed && !Known && UI.HintAge<9);
    const bool Stamina=UI.Help!=EPrimalHelp::Off && !Fly && Energy<.995;
    const double Ease=1-FMath::Exp(-5*Dt);
    UI.HintAlpha+=((Hint?1:0)-UI.HintAlpha)*Ease;
    UI.StaminaAlpha+=((Stamina?1:0)-UI.StaminaAlpha)*Ease;
    const int32 Mark=NestAhead(UI.NestMark);
    if (Mark!=UI.NestMark && UI.NestAlpha<.05) UI.NestMark=Mark;
    // Up in the trees, or below one. At the place the key for it takes over.
    const bool Up=Pos.Z-Valley->HeightAt(Pos)>250.;
    const bool Seek=UI.Help!=EPrimalHelp::Off && !Fly && NestAt==INDEX_NONE && Now!=EPrimalHint::Nest && Mark!=INDEX_NONE && Mark==UI.NestMark &&
        (Up || FVector::Dist2D(Valley->Nests[Mark].Frame.GetLocation(),Pos)<2500.);
    UI.NestAlpha+=((Seek?.9:0)-UI.NestAlpha)*Ease;
    const bool Ask=Troop && !Fly && Western() && PC->IsInputKeyDown(EKeys::Gamepad_LeftShoulder);
    UI.TroopAlpha+=((Ask?1:0)-UI.TroopAlpha)*(1-FMath::Exp(-18*Dt));
}

// -MenuStudy visits every page, checks the menu logic, saves a picture of each
// step and quits. It leaves the player's settings alone.
void APrimalPawn::MenuStudy(double Dt)
{
    const int Now=++UI.StudyFrame;
    // Long enough for shaders and textures to settle on the start screen.
    constexpr int First=900, Gap=150;
    auto Test=[&](bool Ok,const TCHAR* Name)
    {
        UE_LOG(LogTemp,Display,TEXT("PRIMAL %s %s"),Ok?TEXT("PASS"):TEXT("FAIL"),Name);
        if (!Ok) ++Failures;
    };
    if (Menu) MenuView(Dt);
    else if (!Photo) { Advance(Dt,Fly || Tree<0?FVector::ZeroVector:FVector::ForwardVector,true,false); Camera(Dt); }
    if (Now<First || (Now-First)%(Gap/2)) return;
    const int Half=(Now-First)/(Gap/2), Step=Half/2;
    static const TCHAR* Names[]={TEXT("Title"),TEXT("Female"),TEXT("Juvenile"),TEXT("Settings"),TEXT("Controls"),TEXT("Play"),TEXT("Climb"),
        TEXT("Pause"),TEXT("PauseSettings"),TEXT("Photo"),TEXT("Flight"),TEXT("NestMark")};
    if (Step>=int(UE_ARRAY_COUNT(Names)))
    {
        UE_LOG(LogTemp,Display,TEXT("PRIMAL MENU failures=%d"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
        return;
    }
    if (Half%2)
    {
        if (Step==11) Test(UI.NestAlpha>.5,TEXT("a mark shows the next nest place"));
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Menu%02d%s.png"),Step,Names[Step]),true,false);
        return;
    }
    TArray<FPrimalRow> Rows;
    switch (Step)
    {
    case 0:
        MenuRows(Rows);
        Test(Menu && UI.Page==EPage::Title && Rows.Num()==6,TEXT("start screen"));
        ToggleMenu();
        Test(Menu,TEXT("escape stays on the start screen"));
        break;
    case 1:
        UI.Selected=1;
        MenuChoose(EItem::Chimp);
        MenuChoose(EItem::Female);
        Test(ChimpIndex==1 && UI.Page==EPage::Chimp,TEXT("choose the female"));
        break;
    case 2: MenuChoose(EItem::Juvenile); Test(ChimpIndex==2,TEXT("choose the juvenile")); break;
    case 3:
    {
        MenuChoose(EItem::Male);
        ToggleMenu();
        Test(UI.Page==EPage::Title && UI.Selected==1,TEXT("back keeps the selection"));
        MenuChoose(EItem::Settings);
        const int Look=LookIndex, Limit=PlayLimit;
        for (int I=0;I<FPrimalLook::Count;++I) MenuChange(EItem::Look,-1);
        for (int I=0;I<4;++I) MenuChange(EItem::Limit,1);
        Test(LookIndex==Look && PlayLimit==Limit,TEXT("settings cycle"));
        MenuRows(Rows);
        bool Fits=Rows.Num()==10;
        for (int I=1;I<Rows.Num();++I) Fits&=Rows[I].Box.Min.Y>=Rows[I-1].Box.Max.Y && Rows[I].Box.Max.Y<950;
        Test(Fits,TEXT("settings rows fit"));
        break;
    }
    case 4: ToggleMenu(); MenuChoose(EItem::Controls); break;
    case 5: ToggleMenu(); MenuChoose(EItem::Play); Test(!Menu,TEXT("play")); Energy=.55; break;
    case 6:
    {
        // Put the animal on the nearest trunk through the usual approach.
        double Best=1.e9;
        FVector Base=Pos;
        for (const auto& T:Valley->Trees)
            if (T.Height>900 && FVector::Dist2D(T.Base,Pos)<Best) { Best=FVector::Dist2D(T.Base,Pos); Base=T.Base; }
        const FVector To=(Base-Pos).GetSafeNormal2D();
        Yaw=To.Rotation().Yaw;
        for (int I=0;I<1500 && !Climbing();++I) Advance(1./60,FVector::ForwardVector,false,false);
        Test(Mode==EPrimalMotion::Climb,TEXT("reach a trunk"));
        Energy=.4;
        Camera(1);
        break;
    }
    case 7: ToggleMenu(); Test(Menu && UI.Page==EPage::Pause,TEXT("pause")); break;
    case 8: MenuChoose(EItem::Settings); break;
    case 9:
        ToggleMenu();
        MenuChoose(EItem::Restart);
        ToggleMenu();
        MenuChoose(EItem::Photo);
        Test(Photo && !Menu,TEXT("photo mode from the menu"));
        break;
    case 10:
        ToggleMenu();
        Test(!Photo && !Menu,TEXT("escape leaves photo mode"));
        ToggleMenu();
        MenuChoose(EItem::Leave);
        Test(Menu && UI.Page==EPage::Title,TEXT("quit to start screen"));
        MenuChoose(EItem::Fly);
        Test(Fly && !Menu,TEXT("fly over the forest"));
        break;
    case 11: Fly=false; StartRoam(34,60); break;
    }
}
