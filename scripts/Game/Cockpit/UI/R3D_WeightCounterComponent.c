//! A takeoff weight limit for this aircraft on one runway of one airfield (R3D_AirfieldData.m_sName, runway name;
//! an empty runway is any runway there)
[BaseContainerProps(), SCR_BaseContainerCustomTitleFields({"m_sAirfield", "m_sRunway"})]
class R3D_TakeoffWeightLimit
{
	[Attribute("", UIWidgets.EditBox, "Airfield name, as in its airfield config (e.g. Arland, Everon)")]
	string m_sAirfield;

	[Attribute("", UIWidgets.EditBox, "Runway name (e.g. 07); empty: every runway of that airfield")]
	string m_sRunway;

	[Attribute("0", UIWidgets.EditBox, "Heaviest takeoff weight from that runway, kg")]
	float m_fMaxKg;
}

class R3D_WeightCounterComponentClass : ScriptComponentClass
{
}

//! Arma Reforger aircraft HUD panel for the pilot: the aircraft's weight now and, at an airfield with a limit set
//! here, the heaviest weight it can take off with there. Shown to the local pilot on the ground (and in the air
//! when m_bShowInAir), red when the weight is over the limit.
class R3D_WeightCounterComponent : ScriptComponent
{
	[Attribute("{8B47CE429C2F8E16}UI/layouts/HUD/R3D_WeightCounter.layout", UIWidgets.ResourceNamePicker, "Panel layout (RichText widgets Labels and Values)", "layout")]
	protected ResourceName m_sLayout;

	[Attribute(desc: "Takeoff weight limits per airfield and runway (this aircraft's)")]
	protected ref array<ref R3D_TakeoffWeightLimit> m_aLimits;

	[Attribute("0", UIWidgets.EditBox, "Limit where no airfield limit applies (e.g. the aircraft's maximum), kg; 0 none")]
	protected float m_fDefaultMaxKg;

	[Attribute("3000", UIWidgets.EditBox, "Within this distance of an airfield's runway its limits apply, metres")]
	protected float m_fAirfieldRange;

	[Attribute("0", UIWidgets.CheckBox, "Also shown in flight")]
	protected bool m_bShowInAir;

	protected Widget m_wRoot;
	protected RichTextWidget m_wLabels;
	protected RichTextWidget m_wValues;
	protected bool m_bFailed;
	protected R3D_AircraftMassComponent m_Mass;
	protected BaseCompartmentManagerComponent m_Seats;

	protected static const int UPDATE_MS = 250;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp())
			return;
		m_Mass = R3D_AircraftMassComponent.Cast(owner.FindComponent(R3D_AircraftMassComponent));
		m_Seats = BaseCompartmentManagerComponent.Cast(owner.FindComponent(BaseCompartmentManagerComponent));
		GetGame().GetCallqueue().CallLater(Update, UPDATE_MS, true);
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Update);
		Hide();
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! The weight now, kg: the mass component's count where there is one, else the physics mass
	float GetWeight()
	{
		if (m_Mass)
			return m_Mass.GetTotalMass();
		Physics ph = GetOwner().GetPhysics();
		if (ph)
			return ph.GetMass();
		return 0;
	}

	//! The limit that applies where the aircraft is, kg (0: none); where = "Arland 07", "Everon", or ""
	float GetLimit(out string where)
	{
		where = "";
		vector pos = GetOwner().GetOrigin();
		R3D_AirfieldData af = R3D_Airfields.FindNearest(pos);
		if (af && m_aLimits && NearRunway(af, pos))
		{
			// the runway it is on or lined up with, else the airfield's most restrictive one with a limit
			R3D_AirfieldRunway rwy = RunwayHere(af, pos);
			float best = 0;
			foreach (R3D_TakeoffWeightLimit l : m_aLimits)
			{
				if (!l || l.m_fMaxKg <= 0 || l.m_sAirfield != af.m_sName)
					continue;
				if (!l.m_sRunway.IsEmpty())
				{
					if (rwy && l.m_sRunway != rwy.m_sName)
						continue;
					R3D_AirfieldRunway named = af.FindRunway(l.m_sRunway);
					if (!named || !named.m_bTakeoff)
						continue;	// no such takeoff runway here
				}
				if (best <= 0 || l.m_fMaxKg < best)
				{
					best = l.m_fMaxKg;
					where = af.m_sName;
					if (!l.m_sRunway.IsEmpty())
						where = af.m_sName + " " + l.m_sRunway;
				}
			}
			if (best > 0)
				return best;
		}
		return m_fDefaultMaxKg;
	}

	protected bool NearRunway(R3D_AirfieldData af, vector pos)
	{
		if (!af.m_aRunways)
			return false;
		foreach (R3D_AirfieldRunway r : af.m_aRunways)
		{
			if (R3D_AirfieldData.DistanceToSegmentXZ(pos, r.m_vThreshold, r.GetPoint(r.m_fLength)) <= m_fAirfieldRange)
				return true;
		}
		return false;
	}

	//! A takeoff runway the aircraft stands on facing along it (within 30 deg), or null
	protected R3D_AirfieldRunway RunwayHere(R3D_AirfieldData af, vector pos)
	{
		vector fwd = GetOwner().GetTransformAxis(2);
		fwd[1] = 0;
		fwd.Normalize();
		foreach (R3D_AirfieldRunway r : af.m_aRunways)
		{
			if (!r.m_bTakeoff)
				continue;
			vector dir = r.GetDir();
			if (vector.Dot(dir, fwd) < 0.87)
				continue;
			vector thr = r.m_vThreshold;
			vector rel = pos - thr;
			rel[1] = 0;
			float along = vector.Dot(rel, dir);
			vector side = rel - dir * along;
			if (along >= -50 && along <= r.m_fLength && side.Length() <= r.m_fWidth * 0.5 + 10)
				return r;
		}
		return null;
	}

	//------------------------------------------------------------------------------------------------
	protected bool LocalPilot()
	{
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		if (!me || !m_Seats)
			return false;
		array<BaseCompartmentSlot> seats = {};
		m_Seats.GetCompartments(seats);
		foreach (BaseCompartmentSlot s : seats)
		{
			if (s && s.GetType() == ECompartmentType.PILOT && s.GetOccupant() == me)
				return true;
		}
		return false;
	}

	protected bool OnGround()
	{
		VehicleWheeledSimulation ws = VehicleWheeledSimulation.Cast(GetOwner().FindComponent(VehicleWheeledSimulation));
		if (!ws)
			return true;
		for (int w = 0; w < ws.WheelCount(); w++)
		{
			if (ws.WheelHasContact(w))
				return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	protected void Update()
	{
		// the controls popup covers this place for its 20 seconds
		if (!GetOwner() || !LocalPilot() || (!m_bShowInAir && !OnGround()) || R3D_ControlsHintDisplay.IsOnScreen())
		{
			Hide();
			return;
		}
		if (!Show())
			return;
		float kg = GetWeight();
		string where;
		float limit = GetLimit(where);
		string labels = "WEIGHT";
		string values = FormatTons(kg);
		if (limit > 0)
		{
			labels += "\nMAX TAKEOFF";
			string lim = FormatTons(limit);
			if (!where.IsEmpty())
				lim += "  (" + where + ")";
			values += "\n" + lim;
			float margin = limit - kg;
			labels += "\n";
			if (margin >= 0)
				values += "\n" + FormatTons(margin) + " to spare";
			else
				values += "\n" + FormatTons(-margin) + " over";
		}
		m_wLabels.SetText(labels);
		m_wValues.SetText(values);
		Color c = Color.FromRGBA(255, 255, 255, 255);
		if (limit > 0 && kg > limit)
			c = Color.FromRGBA(255, 90, 70, 255);
		else if (limit > 0 && kg > limit * 0.97)
			c = Color.FromRGBA(255, 200, 80, 255);
		m_wValues.SetColor(c);
	}

	static string FormatTons(float kg)
	{
		return string.Format("%1 t", (Math.Round(kg / 100) / 10).ToString(-1, 1));
	}

	//! The panel is on screen
	bool IsShown()
	{
		return m_wRoot != null;
	}

	protected bool Show()
	{
		if (m_wRoot)
			return true;
		if (m_bFailed)
			return false;
		WorkspaceWidget ws = GetGame().GetWorkspace();
		if (!ws)
			return false;
		m_wRoot = ws.CreateWidgets(m_sLayout);
		if (m_wRoot)
		{
			m_wLabels = RichTextWidget.Cast(m_wRoot.FindAnyWidget("Labels"));
			m_wValues = RichTextWidget.Cast(m_wRoot.FindAnyWidget("Values"));
		}
		if (!m_wRoot || !m_wLabels || !m_wValues)
		{
			Print("R3D_WeightCounterComponent: cannot use layout " + m_sLayout, LogLevel.WARNING);
			if (m_wRoot)
				m_wRoot.RemoveFromHierarchy();
			m_wRoot = null;
			m_bFailed = true;
			return false;
		}
		return true;
	}

	protected void Hide()
	{
		if (m_wRoot)
			m_wRoot.RemoveFromHierarchy();
		m_wRoot = null;
		m_wLabels = null;
		m_wValues = null;
	}
}
