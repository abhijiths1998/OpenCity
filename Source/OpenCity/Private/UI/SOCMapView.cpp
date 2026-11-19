#include "UI/SOCMapView.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/OCWaypointSubsystem.h"
#include "Game/OCShopSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Missions/OCMissionSubsystem.h"
#include "Progression/OCProgressionSubsystem.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UI/OCUIStyle.h"
#include "World/OCRoadGraph.h"

void SOCMapView::Construct(const FArguments& InArgs)
{
	World = InArgs._World;
	bMinimap = InArgs._bMinimap;
	MetresAcross = bMinimap ? 520.f : 1600.f;
	CentreOnPlayer();
	Cursor = Centre;
}

void SOCMapView::CentreOnPlayer()
{
	const UWorld* W = World.Get();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (const APawn* P = PC ? PC->GetPawn() : nullptr)
	{
		Centre = FVector2D(P->GetActorLocation());
	}
	bFollow = true;
}

void SOCMapView::CacheRoads() const
{
	if (bRoadsCached)
	{
		return;
	}
	const UWorld* W = World.Get();
	const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	const UOCProgressionSubsystem* Prog = GI ? GI->GetSubsystem<UOCProgressionSubsystem>() : nullptr;
	const FOCRoadGraph* Graph = Prog ? Prog->GetRoadGraph() : nullptr;
	if (!Graph)
	{
		return;
	}
	const TArray<FOCRoadNode>& Nodes = Graph->GetNodes();
	for (const FOCRoadSegment& S : Graph->GetSegments())
	{
		if (Nodes.IsValidIndex(S.A) && Nodes.IsValidIndex(S.B))
		{
			Roads.Add({ FVector2D(Nodes[S.A].Location), FVector2D(Nodes[S.B].Location), S.Gate, S.WidthCm });
		}
	}
	bRoadsCached = true;
}

FVector2D SOCMapView::ToLocal(const FVector& WorldPos, const FGeometry& Geometry) const
{
	const FVector2D Size = Geometry.GetLocalSize();
	const double CmPerPx = MetresAcross * 100.0 / FMath::Max(1.0, (double)FMath::Min(Size.X, Size.Y));
	// World X is east (right), world Y is south (down): the screen's axes, north up.
	return Size * 0.5 + (FVector2D(WorldPos) - Centre) / CmPerPx;
}

FVector2D SOCMapView::FromLocal(const FVector2D& Local, const FGeometry& Geometry) const
{
	const FVector2D Size = Geometry.GetLocalSize();
	const double CmPerPx = MetresAcross * 100.0 / FMath::Max(1.0, (double)FMath::Min(Size.X, Size.Y));
	return Centre + (Local - Size * 0.5) * CmPerPx;
}

int32 SOCMapView::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out,
	int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const UWorld* W = World.Get();
	if (!W)
	{
		return Layer;
	}
	CacheRoads();
	const APlayerController* PC = W->GetFirstPlayerController();
	const APawn* Player = PC ? PC->GetPawn() : nullptr;
	SOCMapView* Self = const_cast<SOCMapView*>(this);
	if (bFollow && Player)
	{
		Self->Centre = FVector2D(Player->GetActorLocation());
	}
	const FVector2D Size = Geometry.GetLocalSize();
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");

	// Sea-dark background.
	FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(), White, ESlateDrawEffect::None,
		bMinimap ? OCUI::Sea : FLinearColor(OCUI::Sea.R, OCUI::Sea.G, OCUI::Sea.B, 1.f));
	++Layer;

	// Roads (only those near the view).
	const UGameInstance* GI = W->GetGameInstance();
	const UOCProgressionSubsystem* Prog = GI ? GI->GetSubsystem<UOCProgressionSubsystem>() : nullptr;
	const TSet<FName> Closed = Prog ? Prog->GetClosedGates() : TSet<FName>();
	const double ViewCm = MetresAcross * 100.0 * 0.75;
	const double CmPerPx = MetresAcross * 100.0 / FMath::Max(1.0, (double)FMath::Min(Size.X, Size.Y));
	TArray<FVector2D> Pts;
	Pts.SetNum(2);
	for (const FRoadLine& R : Roads)
	{
		if (FMath::Abs(R.A.X - Centre.X) > ViewCm + 20000.0 || FMath::Abs(R.A.Y - Centre.Y) > ViewCm + 20000.0)
		{
			continue;
		}
		Pts[0] = Size * 0.5 + (R.A - Centre) / CmPerPx;
		Pts[1] = Size * 0.5 + (R.B - Centre) / CmPerPx;
		const bool bClosed = !R.Gate.IsNone() && Closed.Contains(R.Gate);
		const float Thick = FMath::Clamp((float)(R.WidthCm / CmPerPx), 1.2f, 7.f);
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Pts, ESlateDrawEffect::None,
			bClosed ? OCUI::RoadClosed : OCUI::Road, true, Thick);
	}
	++Layer;

	// The route to the target.
	if (const UOCWaypointSubsystem* Way = W->GetSubsystem<UOCWaypointSubsystem>())
	{
		TArray<FVector2D> RoutePts;
		for (const FVector& P : Way->GetRoute())
		{
			RoutePts.Add(ToLocal(P, Geometry));
		}
		if (RoutePts.Num() >= 2)
		{
			FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), RoutePts, ESlateDrawEffect::None, OCUI::Accent, true, 3.5f);
		}
		FVector Target;
		if (Way->GetTarget(Target))
		{
			const FVector2D T = ToLocal(Target, Geometry);
			FSlateDrawElement::MakeBox(Out, Layer + 1, Geometry.ToPaintGeometry(FVector2f(14.f, 14.f), FSlateLayoutTransform(FVector2f(T - FVector2D(7.0, 7.0)))),
				White, ESlateDrawEffect::None, OCUI::Accent);
		}
	}
	Layer += 2;

	// Missions on offer: gold squares.
	if (const UOCMissionSubsystem* Missions = W->GetSubsystem<UOCMissionSubsystem>())
	{
		if (!Missions->IsMissionActive())
		{
			for (const UOCMissionData* M : Missions->GetAvailableMissions())
			{
				const FVector2D P = ToLocal(M->StartLocation, Geometry);
				FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2f(12.f, 12.f), FSlateLayoutTransform(FVector2f(P - FVector2D(6.0, 6.0)))),
					White, ESlateDrawEffect::None, OCUI::Gold);
			}
		}
	}
	++Layer;

	// Beppe's shops: teal squares.
	if (const UOCShopSubsystem* Shops = W->GetSubsystem<UOCShopSubsystem>())
	{
		for (const FVector& S : Shops->GetShopLocations())
		{
			const FVector2D P = ToLocal(S, Geometry);
			FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2f(10.f, 10.f), FSlateLayoutTransform(FVector2f(P - FVector2D(5.0, 5.0)))),
				White, ESlateDrawEffect::None, FLinearColor(0.1f, 0.75f, 0.7f));
		}
	}

	// The player: an arrow along the camera's heading.
	if (Player)
	{
		const FVector2D P = ToLocal(Player->GetActorLocation(), Geometry);
		const float Yaw = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation().Yaw : Player->GetActorRotation().Yaw;
		const FVector2D Fwd(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
		const FVector2D Right(-Fwd.Y, Fwd.X);
		const TArray<FVector2D> Arrow = { P + Fwd * 11.0, P - Fwd * 7.0 + Right * 7.0, P - Fwd * 3.0, P - Fwd * 7.0 - Right * 7.0, P + Fwd * 11.0 };
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Arrow, ESlateDrawEffect::None, OCUI::Text, true, 3.f);
	}
	++Layer;

	// Full map: the cursor.
	if (!bMinimap)
	{
		const FVector2D C = ToLocal(FVector(Cursor.X, Cursor.Y, 0.0), Geometry);
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), { C - FVector2D(14.0, 0.0), C + FVector2D(14.0, 0.0) }, ESlateDrawEffect::None, OCUI::Text, true, 2.f);
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), { C - FVector2D(0.0, 14.0), C + FVector2D(0.0, 14.0) }, ESlateDrawEffect::None, OCUI::Text, true, 2.f);
	}
	return Layer;
}

FReply SOCMapView::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (bMinimap)
	{
		return FReply::Unhandled();
	}
	Cursor = FromLocal(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()), Geometry);
	if (Event.IsMouseButtonDown(EKeys::RightMouseButton))
	{
		// Drag to pan.
		const double CmPerPx = MetresAcross * 100.0 / FMath::Max(1.0, (double)FMath::Min(Geometry.GetLocalSize().X, Geometry.GetLocalSize().Y));
		Centre -= FVector2D(Event.GetCursorDelta()) * CmPerPx / Geometry.Scale;
		bFollow = false;
	}
	return FReply::Handled();
}

FReply SOCMapView::OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (bMinimap)
	{
		return FReply::Unhandled();
	}
	Zoom(Event.GetWheelDelta() > 0.f ? 0.8f : 1.25f);
	return FReply::Handled();
}

FReply SOCMapView::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (bMinimap || Event.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	Cursor = FromLocal(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()), Geometry);
	if (OnPick)
	{
		OnPick();
	}
	return FReply::Handled();
}
