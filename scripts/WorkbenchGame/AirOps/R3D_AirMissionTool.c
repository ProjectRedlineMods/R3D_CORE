#ifdef WORKBENCH
// Arma Reforger (Enfusion) - World Editor tool for R3D air missions (R3D_AirMissionEntity, scripts/Game/AirOps/R3D_AirMission.c).
[WorkbenchToolAttribute(
	"R3D Air Mission",
	"Draw an AI aircraft route for R3D air missions."
	+ "\n1. Press 'New mission here' (or select an R3D_AirMissionEntity)."
	+ "\n2. Click the terrain: a waypoint is added at the end of the route, at the altitude set below."
	+ "\n   Ctrl+click: inserted into the nearest leg.  Delete: removes the waypoint nearest the mouse."
	+ "\n   Shift+wheel: raises / lowers the waypoint nearest the mouse."
	+ "\n3. Select a waypoint in the mission's properties to set its speed and actions (drop, land, orbit...)."
	+ "\n4. Red legs have a problem (terrain, turn, climb, run-in): 'Check route' lists them. 'Preview' flies a ghost.",
	awesomeFontCode: 0xF072)]
class R3D_AirMissionTool : WorldEditorTool
{
	[Attribute("300", UIWidgets.EditBox, "New waypoints: altitude, metres", category: "New waypoints")]
	protected float m_fAltitude;

	[Attribute("0", UIWidgets.ComboBox, "New waypoints: altitude measured from", "", ParamEnumArray.FromEnum(R3D_EAirAltRef), category: "New waypoints")]
	protected R3D_EAirAltRef m_eAltRef;

	[Attribute("0", UIWidgets.EditBox, "New waypoints: speed, km/h (0: the mission's speed)", category: "New waypoints")]
	protected float m_fSpeed;

	[Attribute("25", UIWidgets.EditBox, "Shift+wheel step, metres", category: "New waypoints")]
	protected float m_fWheelStep;

	protected vector m_vMouse;
	protected bool m_bMouseValid;

	//------------------------------------------------------------------------------------------------
	[ButtonAttribute("New mission here")]
	protected void NewMission()
	{
		vector at = CameraGround();
		int layer = m_API.GetCurrentEntityLayerId();
		m_API.BeginEntityAction("R3D air mission: new");
		IEntitySource src = m_API.CreateEntity("R3D_AirMissionEntity", "", layer, null, at, vector.Zero);
		m_API.EndEntityAction();
		if (!src)
		{
			Print("R3D Air Mission: could not create the mission entity", LogLevel.ERROR);
			return;
		}
		m_API.ClearEntitySelection();
		m_API.AddToEntitySelection(src);
		Print("R3D Air Mission: new mission at " + at + ". Set its aircraft prefab, then click the terrain to add waypoints.", LogLevel.NORMAL);
	}

	[ButtonAttribute("Check route")]
	protected void CheckRoute()
	{
		R3D_AirMissionEntity m = Mission();
		if (m)
			m.Recheck(true);
	}

	[ButtonAttribute("Preview")]
	protected void Preview()
	{
		R3D_AirMissionEntity m = Mission();
		if (m)
			m.StartPreview();
	}

	//------------------------------------------------------------------------------------------------
	//! The selected mission entity (its source and the entity)
	protected IEntitySource MissionSource()
	{
		for (int i = 0; i < m_API.GetSelectedEntitiesCount(); i++)
		{
			IEntitySource src = m_API.GetSelectedEntity(i);
			if (src && R3D_AirMissionEntity.Cast(m_API.SourceToEntity(src)))
				return src;
		}
		return null;
	}

	protected R3D_AirMissionEntity Mission()
	{
		IEntitySource src = MissionSource();
		if (!src)
		{
			Print("R3D Air Mission: select an R3D_AirMissionEntity first (or press 'New mission here')", LogLevel.WARNING);
			return null;
		}
		return R3D_AirMissionEntity.Cast(m_API.SourceToEntity(src));
	}

	protected vector CameraGround()
	{
		vector mat[4];
		m_API.GetWorld().GetCurrentCamera(mat);
		vector at = mat[3] + mat[2] * 300;
		at[1] = m_API.GetTerrainSurfaceY(at[0], at[2]);
		return at;
	}

	//------------------------------------------------------------------------------------------------
	override void OnMouseMoveEvent(float x, float y)
	{
		vector start, end, dir;
		m_bMouseValid = m_API.TraceWorldPos(x, y, TraceFlags.WORLD, start, end, dir);
		if (m_bMouseValid)
			m_vMouse = end;
	}

	override void OnMousePressEvent(float x, float y, WETMouseButtonFlag buttons)
	{
		if (buttons != WETMouseButtonFlag.LEFT)
			return;
		vector start, end, dir;
		if (!m_API.TraceWorldPos(x, y, TraceFlags.WORLD, start, end, dir))
			return;
		IEntitySource src = MissionSource();
		if (!src)
			return;	// nothing selected: let the click select
		R3D_AirMissionEntity m = R3D_AirMissionEntity.Cast(m_API.SourceToEntity(src));
		int index = m.CountWaypoints();
		if (GetModifierKeyState(ModifierKey.CONTROL) && index >= 2)
			index = NearestLeg(m, end);
		AddWaypoint(src, m, index, end);
	}

	override void OnKeyPressEvent(KeyCode key, bool isAutoRepeat)
	{
		if (key != KeyCode.KC_DELETE || isAutoRepeat || !m_bMouseValid)
			return;
		IEntitySource src = MissionSource();
		if (!src)
			return;
		R3D_AirMissionEntity m = R3D_AirMissionEntity.Cast(m_API.SourceToEntity(src));
		int i = NearestPoint(m, m_vMouse);
		if (i < 0)
			return;
		m_API.BeginEntityAction("R3D air mission: remove waypoint");
		m_API.RemoveObjectArrayVariableMember(src, null, "m_aWaypoints", i);
		m_API.EndEntityAction();
		Recheck(src);
	}

	override void OnWheelEvent(int delta)
	{
		if (!GetModifierKeyState(ModifierKey.SHIFT) || !m_bMouseValid)
			return;
		IEntitySource src = MissionSource();
		if (!src)
			return;
		R3D_AirMissionEntity m = R3D_AirMissionEntity.Cast(m_API.SourceToEntity(src));
		int i = NearestPoint(m, m_vMouse);
		if (i < 0)
			return;
		float alt = m.GetWaypoint(i).m_fAltitude;
		if (delta > 0)
			alt += m_fWheelStep;
		else
			alt = Math.Max(alt - m_fWheelStep, 0);
		m_API.BeginEntityAction("R3D air mission: waypoint altitude");
		m_API.SetVariableValue(src, {new ContainerIdPathEntry("m_aWaypoints", i)}, "m_fAltitude", alt.ToString());
		m_API.EndEntityAction();
		Recheck(src);
	}

	//------------------------------------------------------------------------------------------------
	protected void AddWaypoint(IEntitySource src, R3D_AirMissionEntity m, int index, vector world)
	{
		vector local = m.CoordToLocal(world);
		m_API.BeginEntityAction("R3D air mission: add waypoint");
		if (!m_API.CreateObjectArrayVariableMember(src, null, "m_aWaypoints", "R3D_AirWaypoint", index))
		{
			m_API.EndEntityAction();
			Print("R3D Air Mission: could not add a waypoint at " + index, LogLevel.WARNING);
			return;
		}
		array<ref ContainerIdPathEntry> path = {new ContainerIdPathEntry("m_aWaypoints", index)};
		m_API.SetVariableValue(src, path, "m_vPosition", string.Format("%1 0 %2", local[0], local[2]));
		m_API.SetVariableValue(src, path, "m_fAltitude", m_fAltitude.ToString());
		m_API.SetVariableValue(src, path, "m_eAltRef", ((int)m_eAltRef).ToString());
		if (m_fSpeed > 0)
			m_API.SetVariableValue(src, path, "m_fSpeedKmh", m_fSpeed.ToString());
		m_API.SetVariableValue(src, path, "m_sName", "WP" + index);
		m_API.EndEntityAction();
		Recheck(src);
	}

	protected void Recheck(IEntitySource src)
	{
		R3D_AirMissionEntity m = R3D_AirMissionEntity.Cast(m_API.SourceToEntity(src));
		if (m)
			m.Recheck();
	}

	//! The waypoint nearest a world point (on the map, XZ), -1 if none within 300 m
	protected int NearestPoint(R3D_AirMissionEntity m, vector p)
	{
		int best = -1;
		float bestD = 300;
		for (int i = 0; i < m.CountWaypoints(); i++)
		{
			float d = vector.DistanceXZ(m.GetWaypointWorld(i), p);
			if (d < bestD)
			{
				bestD = d;
				best = i;
			}
		}
		return best;
	}

	//! The index a point inserted into the nearest leg gets (between its two waypoints)
	protected int NearestLeg(R3D_AirMissionEntity m, vector p)
	{
		int best = m.CountWaypoints();
		float bestD = 1e9;
		for (int i = 1; i < m.CountWaypoints(); i++)
		{
			vector a = m.GetWaypointWorld(i - 1);
			vector b = m.GetWaypointWorld(i);
			a[1] = 0;
			b[1] = 0;
			vector q = p;
			q[1] = 0;
			vector ab = b - a;
			float t = Math.Clamp(vector.Dot(q - a, ab) / Math.Max(vector.Dot(ab, ab), 0.01), 0, 1);
			float d = vector.Distance(a + ab * t, q);
			if (d < bestD)
			{
				bestD = d;
				best = i;
			}
		}
		return best;
	}
}
#endif
