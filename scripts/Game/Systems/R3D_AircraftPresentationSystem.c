//! Puts what players see of an aircraft in the right order in each frame, on machines that do not simulate it:
//! physics -> the aircraft placed where it is drawn (AfterPhysics) -> cameras (their EOnPostFrame) -> HUDs (PostFrame).
//! Placed in its own EOnFrame, a received aircraft was moved before the camera, which still had last frame's place:
//! seen from the cockpit everything was a frame (more than a metre at 300 km/h) off, so the HUD found no eye point
//! near the camera and drew nothing, and a camera following close outside saw it jitter.
class R3D_AircraftPresentationSystem : GameSystem
{
	protected ref array<R3D_NwkPlaneMovementComponent> m_aMovement = {};
	protected ref array<R3D_HUDComponent> m_aHUDs = {};

	override static void InitInfo(WorldSystemInfo outInfo)
	{
		super.InitInfo(outInfo);
		outInfo.SetAbstract(false).AddPoint(WorldSystemPoint.AfterPhysics).AddPoint(WorldSystemPoint.PostFrame);
	}

	static R3D_AircraftPresentationSystem Get(BaseWorld world)
	{
		ChimeraWorld w = ChimeraWorld.CastFrom(world);
		if (!w)
			return null;
		return R3D_AircraftPresentationSystem.Cast(w.FindSystem(R3D_AircraftPresentationSystem));
	}

	// removal only clears the slot (it may happen during an update); cleared slots are dropped after each update
	void RegisterMovement(R3D_NwkPlaneMovementComponent c)
	{
		if (c && m_aMovement.Find(c) == -1)
			m_aMovement.Insert(c);
	}

	void UnregisterMovement(R3D_NwkPlaneMovementComponent c)
	{
		int i = m_aMovement.Find(c);
		if (i != -1)
			m_aMovement[i] = null;
	}

	void RegisterHUD(R3D_HUDComponent c)
	{
		if (c && m_aHUDs.Find(c) == -1)
			m_aHUDs.Insert(c);
	}

	void UnregisterHUD(R3D_HUDComponent c)
	{
		int i = m_aHUDs.Find(c);
		if (i != -1)
			m_aHUDs[i] = null;
	}

	override void OnUpdatePoint(WorldUpdatePointArgs args)
	{
		if (args.GetPoint() == WorldSystemPoint.AfterPhysics)
		{
			foreach (R3D_NwkPlaneMovementComponent m : m_aMovement)
			{
				if (m)
					m.PlaceRemote();
			}
			for (int i = m_aMovement.Count() - 1; i >= 0; i--)
			{
				if (!m_aMovement[i])
					m_aMovement.Remove(i);
			}
			return;
		}
		R3D_ControlPanelDialog panel = R3D_ControlPanelDialog.GetOpen();
		if (panel)
			panel.PlaceCamera();
		float timeSlice = args.GetTimeSliceSeconds();
		foreach (R3D_HUDComponent h : m_aHUDs)
		{
			if (h)
				h.UpdateHUD(timeSlice);
		}
		for (int j = m_aHUDs.Count() - 1; j >= 0; j--)
		{
			if (!m_aHUDs[j])
				m_aHUDs.Remove(j);
		}
	}
}