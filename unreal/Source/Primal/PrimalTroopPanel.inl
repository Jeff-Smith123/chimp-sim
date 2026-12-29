// What LB and the D-pad do, laid out like the D-pad, while LB is held. It shows
// with the help switched off too, since holding LB asks for it.
static void PaintTroopPad(const FPrimalTroop& T,FBrush& D)
{
    D.A=T.Host.UI.TroopAlpha;
    if (D.A<=.01) return;
    const auto* PC=Cast<APlayerController>(T.Host.GetController());
    const bool Near=T.Focus>0 && T.Settled(0);
    const struct { FKey Key; const TCHAR* Arrow; const TCHAR* Label; float X,Y; bool On; } Arms[]={
        {EKeys::Gamepad_DPad_Up,TEXT("\x25B2"),TEXT("Call"),0,-1,T.Seconds>=T.NextCall},
        {EKeys::Gamepad_DPad_Right,TEXT("\x25B6"),TEXT("Groom"),1,0,Near},
        {EKeys::Gamepad_DPad_Down,TEXT("\x25BC"),TEXT("Share fig"),0,1,Near && T.Fruit>0},
        {EKeys::Gamepad_DPad_Left,TEXT("\x25C0"),TEXT("Threaten"),-1,0,Near}};
    // Above the stamina bar, on the side of the controller that has the D-pad.
    const float X=310, Y=D.H-330, Size=66;
    auto Plate=[&](float Column,float Row,FLinearColor Fill)
    {
        FSlateDrawElement::MakeBox(D.Out,D.Layer+1,D.At(X+(Column-.5f)*Size,Y+(Row-.5f)*Size,Size,Size),
            &D.Owner.Cap,ESlateDrawEffect::None,D.Fade(Fill));
    };
    Plate(0,0,Ink(7,11,8,.82f));
    D.Text(TEXT("LB"),X,Y,Bold,26,Leaf,.5f);
    for (const auto& Arm:Arms)
    {
        const bool Pressed=PC && PC->IsInputKeyDown(Arm.Key);
        const FLinearColor Words=Arm.On?White:Ink(196,204,190,.68f);
        Plate(Arm.X,Arm.Y,Pressed?Leaf:Ink(7,11,8,.72f));
        D.Text(Arm.Arrow,X+Arm.X*Size,Y+Arm.Y*Size,Medium,48,Pressed?Ink(7,11,8):Words,.5f);
        D.Text(Arm.Label,X+Arm.X*(1.5f*Size+18),Y+Arm.Y*(1.5f*Size+25),Bold,32,Words,.5f-.5f*Arm.X,2);
    }
}

// Shared Alegreya type, keycaps and screen units from SPrimalInterface.
static void PaintTroop(const FPrimalTroop& T,FBrush& D)
{
    using namespace PrimalSocial;
    if (T.Host.Fly || T.Timed || T.Testing || !T.Ready()) return;
    const bool Pad=T.Host.Gamepad.Active;
    const bool Hints=T.Host.UI.Help!=EPrimalHelp::Off;
    const bool Notes=T.Panel;
    PaintTroopPad(T,D);
    D.A=1;
    if (Notes)
    {
        const float W=482, X=D.W-54-W, Y=D.H-650;
        D.Box(X,Y,W,483,Ink(11,22,17,.91f));
        D.Box(X,Y,4,483,Leaf);
        ++D.Layer;
        D.Text(TEXT("River troop"),X+26,Y+39,Bold,38,Paper);
        D.Text(FString::Printf(TEXT("%d / %d figs"),T.Fruit,FoodCapacity),X+W-22,Y+39,Medium,26,Leaf,1);
        for (int I=1;I<FPrimalTroop::Count;++I)
        {
            const auto& M=T.Members[I];
            const auto& Bond=M.Memory[0];
            const float Top=Y+78+108*(I-1);
            const bool Chosen=I==T.Focus;
            D.Box(X+26,Top-6,W-48,1,Ink(202,219,193,.20f));
            if (Chosen) D.Box(X+12,Top+8,4,76,Leaf);
            D.Text(CastList[I].Name,X+26,Top+22,Bold,32,Chosen?Leaf:Paper);
            D.Text(FString::Printf(TEXT("%.1f m"),.01*T.Gap(I,0)),X+W-22,Top+22,Medium,24,Quiet,1);
            FString State=Activity(M.State);
            if (M.Peer>=0 && (M.State==EAction::Groom || M.State==EAction::Chase || M.State==EAction::Guard))
                State+=FString(TEXT("  /  "))+CastList[M.Peer].Name;
            D.Text(State,X+26,Top+56,Medium,26,Paper);
            const double Value=Bond.Affinity();
            const TCHAR* Attitude=Value<-.24?TEXT("Wary"):Value>.52?TEXT("Bonded"):Value>.13?TEXT("Friendly"):TEXT("Unsure");
            D.Text(Attitude,X+W-22,Top+56,Bold,25,Value<-.24?Ink(255,176,129):Leaf,1);
            D.Text(Recollection(Bond.Last),X+26,Top+84,Medium,22,Quiet);
        }
        D.Box(X+26,Y+401,W-48,1,Ink(202,219,193,.20f));
        D.Text(TEXT("Face a chimp to choose them."),X+26,Y+426,Medium,23,Quiet);
        D.Text(TEXT("Rest near a trunk to gather figs."),X+26,Y+455,Medium,23,Quiet);
    }
    if (Notes || (Hints && (T.Seconds<12. || T.Host.UI.Help==EPrimalHelp::Always)))
    {
        const TArray<FKeyHint> Keyboard={{{TEXT("B")},Notes?TEXT("Close"):TEXT("Troop")},{{TEXT("C")},TEXT("Call")},
            {{TEXT("G")},TEXT("Groom")},{{TEXT("R")},TEXT("Share fig")},{{TEXT("V")},TEXT("Threaten")}};
        const TArray<FKeyHint> Buttons={{{TEXT("R3")},Notes?TEXT("Close"):TEXT("Troop")},{{TEXT("LB"),TEXT("Up")},TEXT("Call")},
            {{TEXT("LB"),TEXT("Right")},TEXT("Groom")},{{TEXT("LB"),TEXT("Down")},TEXT("Share fig")},{{TEXT("LB"),TEXT("Left")},TEXT("Threaten")}};
        D.Hints(Pad?Buttons:Keyboard,D.W-62,78,1,2);
    }
    if (!Hints && !Notes) return;
    if (T.Seconds<T.ToastUntil)
    {
        D.A=FMath::Clamp((T.ToastUntil-T.Seconds)*3.,0.,1.);
        const float Width=D.Measure(T.Toast,Bold,31).X+54;
        D.Box((D.W-Width)*.5f,D.H-232,Width,62,Ink(8,17,11,.79f));
        D.Text(T.Toast,D.W*.5f,D.H-201,Bold,31,Paper,.5f);
    }
    else if (!Notes && T.Focus>0 && T.Gap(0,T.Focus)<280. && T.Host.Speed.Size()<36.)
    {
        D.Text(FString::Printf(TEXT("%s    /    %s"),CastList[T.Focus].Name,Activity(T.Members[T.Focus].State)),
            D.W*.5f,D.H-206,Bold,29,Paper,.5f,2);
    }
}
