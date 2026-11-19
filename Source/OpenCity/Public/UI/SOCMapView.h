#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class UWorld;

/**
 * Top-down map of Marevia drawn from the road graph (M9): roads (closed ones dark red), the
 * waypoint route, mission markers, the target and the player's arrow. North is up. Two uses:
 * the minimap (follows the player, fixed radius) and the full map (pan and zoom with a cursor
 * that sets the waypoint). Pure painting; no per-frame allocation beyond Slate's draw list.
 */
class OPENCITY_API SOCMapView : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SOCMapView) : _bMinimap(true) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UWorld>, World)
		SLATE_ARGUMENT(bool, bMinimap)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	// Full map controls.
	void Pan(const FVector2D& DeltaMetres) { Centre += DeltaMetres * 100.0; bFollow = false; }
	void Zoom(float Factor) { MetresAcross = FMath::Clamp(MetresAcross * Factor, 150.f, 4000.f); }
	void MoveCursor(const FVector2D& DeltaMetres) { Cursor += DeltaMetres * 100.0; }
	void CentreOnPlayer();
	/** World location under the cursor (full map). */
	FVector CursorWorld() const { return FVector(Cursor.X, Cursor.Y, 0.0); }
	void SetCursorToCentre() { Cursor = Centre; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return bMinimap ? FVector2D(270.0, 270.0) : FVector2D(900.0, 900.0); }
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;

	/** Clicked: set the waypoint at the cursor (bound by the map screen). */
	TFunction<void()> OnPick;
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	void CacheRoads() const;
	FVector2D ToLocal(const FVector& World, const FGeometry& Geometry) const;
	FVector2D FromLocal(const FVector2D& Local, const FGeometry& Geometry) const;

	TWeakObjectPtr<UWorld> World;
	bool bMinimap = true;
	bool bFollow = true;
	FVector2D Centre = FVector2D::ZeroVector;   // world cm at the widget centre
	FVector2D Cursor = FVector2D::ZeroVector;   // world cm
	float MetresAcross = 500.f;

	struct FRoadLine { FVector2D A, B; FName Gate; float WidthCm; };
	mutable TArray<FRoadLine> Roads;
	mutable bool bRoadsCached = false;
};
