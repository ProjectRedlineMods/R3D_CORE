//! The live picture of a control panel close-up: a second camera in front of the real panel, drawn into a widget. It has
//! no light of its own, so the panel is as dark at night as the cockpit. R3D_AircraftPresentationSystem places it after the
//! aircraft has moved, so that it does not lag in flight.
class R3D_PanelCamera
{
	static const int INDEX = 7;	// world camera: 6 is the seeker screen, 8 the scopes
	static const float FAR = 30;	// the panel, and what shows past its edge
	static const int MAX_FPS = 15;	// the window keeps its last picture in between; saves most of the cost, a lower resolution or shorter view did not
	static const int HDR_PRIORITY = 16;
	// Exposure SCALE * view ^ POWER from that of the player's view: this camera's own took many seconds to adapt at night. Set for a player who looks at the panel
	static const float EXPOSURE_SCALE = 1.35;
	static const float EXPOSURE_POWER = 0.78;
	static const ResourceName HDR = "{9DEECCABE8357209}Common/Postprocess/HDR.emat";

	protected R3D_OpenPanelAction m_Action;
	protected IEntity m_Aircraft;
	protected vector m_vEye;	// in the aircraft

	//------------------------------------------------------------------------------------------------
	void R3D_PanelCamera(R3D_OpenPanelAction action, UserActionContext context, RenderTargetWidget target)
	{
		m_Action = action;
		m_Aircraft = action.GetOwner();
		m_vEye = m_Aircraft.CoordToLocal(context.GetOrigin()) + action.m_vCameraOffset;
		BaseWorld world = m_Aircraft.GetWorld();
		world.SetCameraType(INDEX, CameraType.PERSPECTIVE);
		world.SetCameraNearPlane(INDEX, action.m_fCameraNear);
		world.SetCameraFarPlane(INDEX, FAR);
		world.SetCameraVerticalFOV(INDEX, action.m_fCameraFOV);
		world.SetCameraPostProcessEffect(INDEX, HDR_PRIORITY, PostProcessEffectType.HDR, HDR);
		Place();
		target.SetWorld(world, INDEX);
		target.SetMaxFPS(MAX_FPS);
	}

	void ~R3D_PanelCamera()
	{
		if (!GetGame() || !GetGame().GetWorld())
			return;
		GetGame().GetWorld().SetCameraHDRBrightness(INDEX, -1);	// automatic again
		GetGame().GetWorld().SetCameraPostProcessEffect(INDEX, HDR_PRIORITY, PostProcessEffectType.HDR, string.Empty);
	}

	//------------------------------------------------------------------------------------------------
	//! Each frame, once the aircraft is where it is drawn
	void Place()
	{
		if (!m_Aircraft)
			return;
		vector mat[4];
		Math3D.DirectionAndUpMatrix(m_Aircraft.VectorToParent(m_Action.m_vCameraDirection.Normalized()), m_Aircraft.VectorToParent(m_Action.m_vCameraUp), mat);
		mat[3] = m_Aircraft.CoordToParent(m_vEye);
		m_Aircraft.GetWorld().SetCameraEx(INDEX, mat);
		Expose();
	}

	protected void Expose()
	{
		int view = 0;
		CameraManager manager = GetGame().GetCameraManager();
		if (manager && manager.CurrentCamera())
			view = manager.CurrentCamera().GetCameraIndex();
		BaseWorld world = m_Aircraft.GetWorld();
		float exposure = world.GetCameraHDRBrightness(view);
		if (exposure > 0)
			world.SetCameraHDRBrightness(INDEX, m_Action.m_fCameraExposure * EXPOSURE_SCALE * Math.Pow(exposure, EXPOSURE_POWER));
	}
}
