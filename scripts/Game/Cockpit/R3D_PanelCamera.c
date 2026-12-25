//! The live picture of a control panel close-up: a second camera in front of the real panel, drawn into a widget, with two soft
//! lights of its own. R3D_AircraftPresentationSystem places it after the aircraft has moved, so that it does not lag in flight.
class R3D_PanelCamera
{
	static const int INDEX = 7;	// world camera: 6 is the seeker screen, 8 the scopes
	static const float NEAR = 0.03;
	static const float FAR = 30;	// the panel, and what shows past its edge
	static const int MAX_FPS = 30;	// the window keeps its last picture in between; saves most of the cost, a lower resolution did not
	static const float LIGHT_ASIDE = 0.45;
	static const float LIGHT_RADIUS = 4;
	static const int HDR_PRIORITY = 16;
	// Exposure from that of the player's view (this camera's own took many seconds to adapt at night): the lower of two curves
	// SCALE * view ^ POWER, one for daylight and one for dusk and night, when the panel is lit mostly by the close-up's lights
	static const float EXPOSURE_DAY_SCALE = 1.41;
	static const float EXPOSURE_DAY_POWER = 0.67;
	static const float EXPOSURE_NIGHT_SCALE = 0.338;
	static const float EXPOSURE_NIGHT_POWER = 0.18;
	static const ResourceName HDR = "{9DEECCABE8357209}Common/Postprocess/HDR.emat";

	protected R3D_OpenPanelAction m_Action;
	protected IEntity m_Aircraft;
	protected vector m_vEye;	// in the aircraft
	protected ref array<LightEntity> m_aLights = {};

	//------------------------------------------------------------------------------------------------
	void R3D_PanelCamera(R3D_OpenPanelAction action, UserActionContext context, RenderTargetWidget target)
	{
		m_Action = action;
		m_Aircraft = action.GetOwner();
		m_vEye = m_Aircraft.CoordToLocal(context.GetOrigin()) + action.m_vCameraOffset;
		BaseWorld world = m_Aircraft.GetWorld();
		world.SetCameraType(INDEX, CameraType.PERSPECTIVE);
		world.SetCameraNearPlane(INDEX, NEAR);
		world.SetCameraFarPlane(INDEX, FAR);
		world.SetCameraVerticalFOV(INDEX, action.m_fCameraFOV);
		world.SetCameraPostProcessEffect(INDEX, HDR_PRIORITY, PostProcessEffectType.HDR, HDR);
		for (int i = 0; i < 2 && action.m_fCameraLight > 0; i++)
		{
			LightEntity light = LightEntity.CreateLight(LightType.POINT, 0, LIGHT_RADIUS, Color.FromRGBA(255, 250, 240, 255), action.m_fCameraLight, m_Aircraft.CoordToParent(m_vEye));
			if (!light)
				continue;
			light.SetLightCameraMask(1 << INDEX);
			m_aLights.Insert(light);
		}
		Place();
		target.SetWorld(world, INDEX);
		target.SetMaxFPS(MAX_FPS);
	}

	void ~R3D_PanelCamera()
	{
		foreach (LightEntity light : m_aLights)
		{
			if (light)
				delete light;
		}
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
		foreach (int i, LightEntity light : m_aLights)
		{
			if (light)
				light.SetOrigin(mat[3] + mat[0] * LIGHT_ASIDE * (i * 2 - 1) + mat[1] * 0.15);
		}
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
			world.SetCameraHDRBrightness(INDEX, Math.Min(EXPOSURE_DAY_SCALE * Math.Pow(exposure, EXPOSURE_DAY_POWER), EXPOSURE_NIGHT_SCALE * Math.Pow(exposure, EXPOSURE_NIGHT_POWER)));
	}
}
