//------------------------------------------------------------------------------------------------
//! A cockpit screen showing the picture of the aircraft's seeker (R3D_TVSeekerComponent, or any
//! R3D_LaserDesignatorComponent): a second camera at the seeker window looking along the seeker line, drawn through a
//! layout onto the screen's material (BCRMap "$rendertarget"), with the layout's symbols over it: the cross, the lock
//! gate (shown while locked) and the pointing cross (where the seeker looks inside its gimbal limits; it flashes
//! near a limit). The screen is the aircraft's own mesh, or a part in a slot (m_sSlot).
//! Visual only and local: it exists only while the local player flies the aircraft, and is dark without electrical power (m_bNeedsPower).
//! The scene is drawn a second time while it is on (m_fResolutionScale keeps that cheap).
//! Separate from R3D_MFDComponent (text and gauge pages), which it does not touch.
class R3D_SeekerScreenComponentClass : ScriptGameComponentClass
{
}

class R3D_SeekerScreenComponent : ScriptGameComponent
{
	[Attribute("", UIWidgets.EditBox, "SlotManagerComponent slot holding the screen part; empty: the screen is in the aircraft's own mesh")]
	string m_sSlot;

	[Attribute("{7E5EE4E25C0A65E1}UI/layouts/Seeker/R3D_SeekerScreen_TV.layout", UIWidgets.ResourceNamePicker, "Layout drawn onto the screen", "layout")]
	ResourceName m_sLayout;

	[Attribute("RTTexture0", UIWidgets.EditBox, "RTTextureWidget in the layout")]
	string m_sRTWidget;

	[Attribute("RenderTarget", UIWidgets.EditBox, "RenderTargetWidget in the layout (the camera picture)")]
	string m_sRenderWidget;

	[Attribute("Content", UIWidgets.EditBox, "Widget holding everything shown with power on (hidden with power off, leaving the black background)")]
	string m_sContentWidget;

	[Attribute("Gate", UIWidgets.EditBox, "Widget shown while the seeker is locked")]
	string m_sGateWidget;

	[Attribute("Pointing", UIWidgets.EditBox, "Widget moved to where the seeker looks inside its gimbal limits")]
	string m_sPointingWidget;

	[Attribute("150", UIWidgets.EditBox, "Travel of the pointing widget at a gimbal limit, layout units from the centre")]
	float m_fPointingTravel;

	[Attribute("6", UIWidgets.EditBox, "World camera index used for the picture (1-31, not one a weapon sight uses)")]
	int m_iCameraIndex;

	[Attribute("0.5", UIWidgets.EditBox, "Resolution scale of the picture")]
	float m_fResolutionScale;

	[Attribute("8000", UIWidgets.EditBox, "Far plane of the picture, m")]
	float m_fFarPlane;

	[Attribute("3", UIWidgets.EditBox, "Field of view when the seeker gives none, degrees")]
	float m_fFieldOfView;

	[Attribute("{A68C509B19E2AD16}Common/Postprocess/R3D_SeekerColors.emat", UIWidgets.ResourceNamePicker, "Colour post-process on the seeker camera (the default is greyscale); empty: none", "emat")]
	ResourceName m_sColorsMaterial;

	[Attribute("{9DEECCABE8357209}Common/Postprocess/HDR.emat", UIWidgets.ResourceNamePicker, "Exposure (HDR) post-process on the seeker camera (the game's standard one); empty: none", "emat")]
	ResourceName m_sHDRMaterial;

	[Attribute("1", UIWidgets.CheckBox, "Dark while the aircraft's electrical power is off (ADM_AirplaneControllerComponent). An aircraft without that component always has its picture")]
	bool m_bNeedsPower;

	static const int PP_COLORS_PRIORITY = 5;	// the priorities vanilla screen effects use for the same effect types
	static const int PP_HDR_PRIORITY = 16;
	static const int MIN_WINDOW_PIXELS = 589824;	// 1024 x 576, see IsWindowLargeEnough

	protected R3D_LaserDesignatorComponent m_Seeker;
	protected ADM_AirplaneControllerComponent m_Controller;
	protected Widget m_wRoot;
	protected RTTextureWidget m_wRT;
	protected RenderTargetWidget m_wRender;
	protected Widget m_wContent;
	protected Widget m_wGate;
	protected Widget m_wPointing;
	protected vector m_vPointingHome;
	protected ScriptCamera m_Camera;
	protected IEntity m_Screen;
	protected bool m_bOn;
	protected float m_fCheck;

	override event protected bool OnTicksOnRemoteProxy()
	{
		return true;
	}

	//------------------------------------------------------------------------------------------------
	bool IsOn()
	{
		return m_bOn;
	}

	override void OnPostInit(IEntity owner)
	{
		if (System.IsConsoleApp() || !GetGame().InPlayMode())
			return;
		SetEventMask(owner, EntityEvent.POSTFRAME);
	}

	override void OnDelete(IEntity owner)
	{
		TurnOff(true);	// the screen entity is going away with the owner; removing the widget drops the render target
	}

	bool HasPower()
	{
		return !m_bNeedsPower || !m_Controller || m_Controller.GetPowerStatus();
	}

	protected bool LocalPilot()
	{
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		if (!me)
			return false;
		CompartmentAccessComponent access = CompartmentAccessComponent.Cast(me.FindComponent(CompartmentAccessComponent));
		if (!access)
			return false;
		BaseCompartmentSlot slot = access.GetCompartment();
		return slot && PilotCompartmentSlot.Cast(slot) && slot.GetOwner() && slot.GetOwner().GetRootParent() == GetOwner();
	}

	//! The local player looks from outside: the screen is not seen, and its picture is a second view of the world to draw
	protected bool IsSeenFromOutside()
	{
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		if (!me)
			return false;
		CameraHandlerComponent cam = CameraHandlerComponent.Cast(me.FindComponent(CameraHandlerComponent));
		return cam && cam.IsInThirdPerson();
	}

	protected IEntity FindScreen()
	{
		if (m_sSlot.IsEmpty())
			return GetOwner();
		SlotManagerComponent slots = SlotManagerComponent.Cast(GetOwner().FindComponent(SlotManagerComponent));
		if (!slots)
			return null;
		EntitySlotInfo slot = slots.GetSlotByName(m_sSlot);
		if (!slot)
			return null;
		return slot.GetAttachedEntity();
	}

	//------------------------------------------------------------------------------------------------
	protected void TurnOn()
	{
		IEntity owner = GetOwner();
		m_Seeker = R3D_LaserDesignatorComponent.Cast(owner.FindComponent(R3D_LaserDesignatorComponent));
		m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		m_Screen = FindScreen();
		if (!m_Seeker || !m_Screen || m_sLayout.IsEmpty())
			return;
		m_wRoot = GetGame().GetWorkspace().CreateWidgets(m_sLayout);
		if (!m_wRoot)
			return;
		m_wRT = RTTextureWidget.Cast(m_wRoot.FindAnyWidget(m_sRTWidget));
		m_wRender = RenderTargetWidget.Cast(m_wRoot.FindAnyWidget(m_sRenderWidget));
		if (!m_wRT || !m_wRender)
		{
			Print("R3D_SeekerScreenComponent: no " + m_sRTWidget + " / " + m_sRenderWidget + " in " + m_sLayout, LogLevel.WARNING);
			m_wRoot.RemoveFromHierarchy();
			m_wRoot = null;
			return;
		}
		m_wContent = m_wRoot.FindAnyWidget(m_sContentWidget);
		m_wGate = m_wRoot.FindAnyWidget(m_sGateWidget);
		m_wPointing = m_wRoot.FindAnyWidget(m_sPointingWidget);
		if (m_wPointing)
		{
			m_vPointingHome = Vector(FrameSlot.GetPosX(m_wPointing), FrameSlot.GetPosY(m_wPointing), 0);
		}

		BaseWorld world = owner.GetWorld();
		m_Camera = ScriptCamera.Cast(GetGame().SpawnEntity(ScriptCamera, world));
		if (m_Camera)
		{
			m_Camera.Index = m_iCameraIndex;
			m_Camera.FreeFly = false;
			m_Camera.ClearEventMask(EntityEvent.FRAME | EntityEvent.POSTFRAME);	// this component places it; no free-fly input handling
		}
		world.SetCameraType(m_iCameraIndex, CameraType.PERSPECTIVE);
		world.SetCameraFarPlane(m_iCameraIndex, m_fFarPlane);
		world.SetCameraNearPlane(m_iCameraIndex, 0.5);
		m_wRender.SetWorld(world, m_iCameraIndex);
		m_wRender.SetResolutionScale(m_fResolutionScale, m_fResolutionScale);
		if (!m_sColorsMaterial.IsEmpty())
			world.SetCameraPostProcessEffect(m_iCameraIndex, PP_COLORS_PRIORITY, PostProcessEffectType.Colors, m_sColorsMaterial);
		if (!m_sHDRMaterial.IsEmpty())
			world.SetCameraPostProcessEffect(m_iCameraIndex, PP_HDR_PRIORITY, PostProcessEffectType.HDR, m_sHDRMaterial);
		m_wRT.SetRenderTarget(m_Screen);
		m_bOn = true;
	}

	protected void TurnOff(bool ownerDeleted = false)
	{
		if (m_wRT && m_Screen && !ownerDeleted)
			m_wRT.RemoveRenderTarget(m_Screen);
		m_Screen = null;
		if (m_Camera && !ownerDeleted)
		{
			BaseWorld world = m_Camera.GetWorld();
			if (world)
			{
				world.SetCameraPostProcessEffect(m_iCameraIndex, PP_COLORS_PRIORITY, PostProcessEffectType.Colors, string.Empty);
				world.SetCameraPostProcessEffect(m_iCameraIndex, PP_HDR_PRIORITY, PostProcessEffectType.HDR, string.Empty);
			}
		}
		if (m_Camera)
			delete m_Camera;
		m_Camera = null;
		if (m_wRoot)
			m_wRoot.RemoveFromHierarchy();
		m_wRoot = null;
		m_wRT = null;
		m_wRender = null;
		m_wContent = null;
		m_wGate = null;
		m_wPointing = null;
		m_bOn = false;
	}

	//------------------------------------------------------------------------------------------------
	//! The game crashes while it draws this picture when the window is small and the player's render scale is under 100 %
	//! (tests at 50 %: 900 x 530 crashes, 1024 x 576 does not). There the screen stays black, with its marks.
	protected bool IsWindowLargeEnough()
	{
		WorkspaceWidget workspace = GetGame().GetWorkspace();
		return workspace && workspace.GetWidth() * workspace.GetHeight() >= MIN_WINDOW_PIXELS;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnPostFrame(IEntity owner, float timeSlice)
	{
		m_fCheck -= timeSlice;
		if (m_fCheck <= 0)
		{
			m_fCheck = 0.5;
			bool want = LocalPilot();
			if (want && !m_bOn)
				TurnOn();
			else if (!want && m_bOn)
				TurnOff();
			if (m_wRender)
				m_wRender.SetVisible(IsWindowLargeEnough());
		}
		if (!m_bOn || !m_Seeker)
			return;
		// bound again each frame: another render-target widget on the same entity (an RT HUD, say) may have re-bound it
		if (m_wRT && m_Screen)
			m_wRT.SetRenderTarget(m_Screen);

		bool powered = HasPower() && !IsSeenFromOutside();
		if (m_wContent)
		{
			m_wContent.SetVisible(powered);
			if (!powered)
				return;	// the picture is not drawn either
		}

		// the camera at the seeker window, along the seeker line, upright with the aircraft
		vector dir = m_Seeker.GetBoresight();
		vector mat[4];
		Math3D.DirectionAndUpMatrix(dir, owner.GetTransformAxis(1), mat);
		mat[3] = m_Seeker.GetOriginWorld();
		BaseWorld world = owner.GetWorld();
		if (m_Camera)
			m_Camera.SetWorldTransform(mat);
		world.SetCameraEx(m_iCameraIndex, mat);
		float fov = m_fFieldOfView;
		R3D_TVSeekerComponent tv = R3D_TVSeekerComponent.Cast(m_Seeker);
		if (tv)
			fov = tv.m_fFieldOfView;
		world.SetCameraVerticalFOV(m_iCameraIndex, fov);

		bool locked = m_Seeker.IsLasing();
		if (m_wGate)
			m_wGate.SetVisible(locked);
		if (m_wPointing)
		{
			vector local = owner.VectorToLocal(dir);
			float az = Math.Atan2(local[0], local[2]) * Math.RAD2DEG;
			float el = Math.Asin(Math.Clamp(local[1], -1, 1)) * Math.RAD2DEG;
			float x = Math.Clamp(az / Math.Max(m_Seeker.m_fAzimuthLimit, 1), -1, 1);
			float y;
			if (el >= 0)
				y = Math.Clamp(el / Math.Max(m_Seeker.m_fElevationUp, 1), 0, 1);
			else
				y = Math.Clamp(el / Math.Max(m_Seeker.m_fElevationDown, 1), -1, 0);
			FrameSlot.SetPos(m_wPointing, m_vPointingHome[0] + x * m_fPointingTravel, m_vPointingHome[1] - y * m_fPointingTravel);
			bool near = m_Seeker.NearLimit(m_Seeker.GetOriginWorld() + dir * 100);
			m_wPointing.SetVisible(!near || Math.Mod(world.GetWorldTime(), 400) < 200);
		}
	}
}
