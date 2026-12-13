//! What an airfield marker outlines
enum R3D_EAirfieldMarker
{
	RUNWAY,			//!< closed shape around the paved runway (both directions are made from it)
	APRON,			//!< closed shape around an apron or parking area
	TAXILANE,		//!< line along a taxiway or taxilane centreline, as far as aircraft may taxi
	TOUCHDOWN_ZONE,	//!< closed shape on a runway where aircraft aim to touch down (landing toward the far end)
	TURNOFF			//!< line from the runway centreline to a taxilane: where aircraft leave or join the runway
}

class R3D_AirfieldMarkerEntityClass : GenericEntityClass
{
}

//! Airfield layout marker. It is placed as the child of a polyline shape (the shape's points are the outline or the
//! centreline), the way vanilla generators sit on their shapes; the World Editor tool "R3D Airfield Markers" creates
//! both. At game start R3D_Airfields builds the airfield's runways, taxi network, spots and paved areas from the
//! markers carrying the same airfield name (they replace a config of that name).
class R3D_AirfieldMarkerEntity : GenericEntity
{
	[Attribute("0", UIWidgets.ComboBox, "What the shape outlines", "", ParamEnumArray.FromEnum(R3D_EAirfieldMarker), category: "Airfield")]
	R3D_EAirfieldMarker m_eType;

	[Attribute("", UIWidgets.EditBox, "Airfield name: every marker of one airfield carries the same name", category: "Airfield")]
	string m_sAirfield;

	[Attribute("", UIWidgets.EditBox, "Name of this piece (optional; used in logs and node names)", category: "Airfield")]
	string m_sName;

	[Attribute("20", UIWidgets.EditBox, "TAXILANE, TURNOFF: paved width, metres", category: "Airfield")]
	float m_fWidth;

	[Attribute("0", UIWidgets.ComboBox, "APRON: what aircraft stop there for", "", ParamEnumArray.FromEnum(R3D_EAirfieldSpot), category: "Airfield")]
	R3D_EAirfieldSpot m_eSpot;

	protected static ref array<R3D_AirfieldMarkerEntity> s_aMarkers = {};
	protected ref array<vector> m_aShapePoints = {};
	protected vector m_aShapeMat[4];
	protected bool m_bShapeMat;	// the parent shape's points (its own space), from its source

	//------------------------------------------------------------------------------------------------
	void R3D_AirfieldMarkerEntity(IEntitySource src, IEntity parent)
	{
		SetEventMask(EntityEvent.INIT);
		// the shape's placement, kept: in the game the shape entity itself is gone after loading (only its child stays)
		if (parent)
		{
			parent.GetWorldTransform(m_aShapeMat);
			m_bShapeMat = true;
		}
		// in the game a shape entity does not give its points (GetPointsPositions is empty there), so they are read
		// from the shape's source, the way vanilla SCR_DummyTargetEntity reads its path
		if (!src || !src.GetParent())
			return;
		BaseContainerList points = src.GetParent().GetObjectArray("Points");
		if (!points)
			return;
		for (int i = 0; i < points.Count(); i++)
		{
			vector v;
			if (points.Get(i).Get("Position", v))
				m_aShapePoints.Insert(v);
		}
	}

	void ~R3D_AirfieldMarkerEntity()
	{
		if (s_aMarkers)
		{
			s_aMarkers.RemoveItem(this);
			R3D_Airfields.MarkersChanged();
		}
	}

	override void EOnInit(IEntity owner)
	{
		if (!s_aMarkers.Contains(this))
			s_aMarkers.Insert(this);
		R3D_Airfields.MarkersChanged();
	}

	//! Markers in the world
	static array<R3D_AirfieldMarkerEntity> GetMarkers()
	{
		return s_aMarkers;
	}

	//! The parent shape's points, in world space (empty without a parent shape)
	bool GetWorldPoints(notnull array<vector> points)
	{
		points.Clear();
		// in the World Editor the shape is there and its own points are current while they are dragged; in the game
		// the shape is gone after loading, and the points and placement read when the marker was created are used
		ShapeEntity shape = ShapeEntity.Cast(GetParent());
		if (shape)
		{
			shape.GetPointsPositions(points);
			if (points.IsEmpty())
				points.Copy(m_aShapePoints);
			foreach (int i, vector p : points)
				points[i] = shape.CoordToParent(p);
			return points.Count() >= 2;
		}
		if (!m_bShapeMat)
			return false;
		foreach (vector q : m_aShapePoints)
			points.Insert(m_aShapeMat[3] + m_aShapeMat[0] * q[0] + m_aShapeMat[1] * q[1] + m_aShapeMat[2] * q[2]);
		return points.Count() >= 2;
	}


	//! A label for logs
	string GetLabel()
	{
		string t = typename.EnumToString(R3D_EAirfieldMarker, m_eType);
		if (m_sName.IsEmpty())
			return string.Format("%1 %2 at %3", m_sAirfield, t, GetOrigin());
		return string.Format("%1 %2 '%3'", m_sAirfield, t, m_sName);
	}
}
