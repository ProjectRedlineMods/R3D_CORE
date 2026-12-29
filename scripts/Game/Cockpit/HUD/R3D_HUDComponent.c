//------------------------------------------------------------------------------------------------
//! One head-up display: the seat's design eye point, the combiner glass outline and the eyebox
[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sName")]
class R3D_HUDUnit
{
	[Attribute("Pilot", UIWidgets.EditBox, "Name, for logs and tests")]
	string m_sName;

	[Attribute("0 0 0", UIWidgets.Coords, "Design eye point, model space: the HUD shows when the camera is near it")]
	vector m_vEye;

	[Attribute("", UIWidgets.Coords, "Combiner glass outline, model space: corners of a convex polygon in order round its edge")]
	ref array<vector> m_aCombiner;

	[Attribute("0.13 0.08 0.3", UIWidgets.Coords, "Eyebox size, metres: width, height, depth (fore-aft) around the design eye. Outside it the display fades out")]
	vector m_vEyebox;

	[Attribute("0.025", UIWidgets.EditBox, "Distance outside the eyebox over which the display fades to nothing, metres")]
	float m_fEyeboxFade;

	[Attribute("15 12 0", UIWidgets.Coords, "Total field of view, degrees either side of the boresight: horizontal, vertical (third value unused)")]
	vector m_vFieldOfView;

	[Attribute("0", UIWidgets.EditBox, "Vertical shift of the field of view, degrees (negative: more of it below the boresight)")]
	float m_fFieldOfViewShift;

	[Attribute("0", UIWidgets.EditBox, "Yaw of the symbology and its field of view from the aircraft's nose, degrees (negative: left). For a seat whose eye is not in line with the glass: turns the boresight onto the glass centre, so the symbols are no longer conformal by this angle")]
	float m_fSymbolYaw;

	[Attribute("0", UIWidgets.EditBox, "Pitch of the symbology and its field of view from the aircraft's nose, degrees (negative: down). For a seat whose eye sits high or low on the glass: moves the whole display up or down on it, so the symbols are no longer conformal by this angle")]
	float m_fSymbolPitch;

	[Attribute("", UIWidgets.EditBox, "Vehicle signal that stows the combiner (0 deployed, 1 stowed; see R3D_SignalToggleAction). The display is off unless it is 0")]
	string m_sStowSignal;

	[Attribute("", UIWidgets.EditBox, "Bone the combiner glass is skinned to (its stow hinge). The visible window and the symbols turn with it, so the display swings with the glass. Its deployed orientation must be the model axes; m_aCombiner and m_vEye are for the deployed glass")]
	string m_sGlassBone;

	[Attribute("30", UIWidgets.EditBox, "With m_sGlassBone: the display is off while the glass is turned further than this from deployed, degrees")]
	float m_fGlassHideAngle;

	[Attribute("0", UIWidgets.CheckBox, "The vehicle spawns with this combiner stowed (sets the stow signal to 1 on the server). Default the anim graph's stow variables to 1 too, so it does not swing up on spawn")]
	bool m_bStartStowed;
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Collimated head-up displays: symbology drawn at infinity, clipped to the combiner and eyebox")]
class R3D_HUDComponentClass : ScriptComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Head-up displays of an ADM aircraft. A HUD shows to the local player when their camera is at one of the units'
//! design eye points (sitting in that seat, first person). Its symbols (R3D_HUDSymbol) are directions at infinity,
//! projected from the camera each frame, so they stay on the outside world when the head moves, keep their angular
//! size when leaning in, and are clipped to the combiner glass as seen from the eye (a porthole). Moving the eye out
//! of the eyebox fades the display out. Drawn locally on a full screen canvas; nothing is replicated and nothing runs
//! on a dedicated server.
class R3D_HUDComponent : ScriptComponent
{
	[Attribute("", UIWidgets.Object, "Head-up displays, one per seat")]
	protected ref array<ref R3D_HUDUnit> m_aUnits;

	[Attribute("", UIWidgets.Object, "Symbols, drawn in order")]
	protected ref array<ref R3D_HUDSymbol> m_aSymbols;

	[Attribute("{B0B6B29B4C7A9F3E}UI/layouts/HUD/R3D_HUD.layout", UIWidgets.ResourceNamePicker, "Layout with a full screen CanvasWidget", "layout")]
	protected ResourceName m_sLayout;

	[Attribute("HUDCanvas", UIWidgets.EditBox, "CanvasWidget in the layout")]
	protected string m_sCanvasWidget;

	[Attribute("0.2 1 0.3 1", UIWidgets.ColorPicker, "Symbol colour")]
	protected ref Color m_Color;

	[Attribute("2", UIWidgets.EditBox, "Line width, pixels at 1080p")]
	protected float m_fLineWidth;

	[Attribute("0.9", UIWidgets.Slider, "Brightness", "0 1 0.05")]
	protected float m_fBrightness;

	[Attribute("0.35", UIWidgets.EditBox, "The HUD is considered only while the camera is this close to a design eye point, metres")]
	protected float m_fViewRange;

	[Attribute("0", UIWidgets.CheckBox, "Draw without electrical power (for testing)")]
	protected bool m_bIgnorePower;

	[Attribute("0", UIWidgets.CheckBox, "Outline the visible window (for setting up the combiner)")]
	protected bool m_bDebugOutline;

	protected ref R3D_AircraftFlightData m_Data;
	protected ref R3D_HUDDraw m_Draw;
	protected Widget m_wRoot;
	protected CanvasWidget m_wCanvas;
	protected bool m_bShown;
	protected R3D_HUDUnit m_ActiveUnit;
	protected float m_fFade;
	protected bool m_bLayoutFailed;
	protected bool m_bDataLive;		// m_Data was updated last frame

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!m_aUnits || m_aUnits.IsEmpty())
			return;
		if (Replication.IsServer())
			GetGame().GetCallqueue().CallLater(StowAtStart, 0, false, owner);
		if (System.IsConsoleApp())
			return;
		// drawn by R3D_AircraftPresentationSystem after the cameras have moved, so the camera and the aircraft it reads
		// are of the same frame (in EOnFrame the camera was still a frame behind an aircraft received over the network)
		R3D_AircraftPresentationSystem presentation = R3D_AircraftPresentationSystem.Get(owner.GetWorld());
		if (presentation)
			presentation.RegisterHUD(this);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: stows the combiners marked m_bStartStowed (replicated vehicle signal, as R3D_SignalToggleAction sets it)
	protected void StowAtStart(IEntity owner)
	{
		if (!owner)
			return;
		SignalsManagerComponent signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		if (!signals)
			return;
		foreach (R3D_HUDUnit u : m_aUnits)
		{
			if (!u.m_bStartStowed || u.m_sStowSignal.IsEmpty())
				continue;
			ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(owner);
			if (controller)
			{
				controller.Rpc_Server_SetSignalValue(u.m_sStowSignal, 1);	// known to R3D_SignalToggleAction on every machine
				continue;
			}
			int idx = signals.AddOrFindMPSignal(u.m_sStowSignal, 0, 30, 0, SignalCompressionFunc.None);
			signals.SetSignalValue(idx, 1);
		}
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(StowAtStart);
		R3D_AircraftPresentationSystem presentation = R3D_AircraftPresentationSystem.Get(owner.GetWorld());
		if (presentation)
			presentation.UnregisterHUD(this);
		if (m_wRoot)
			m_wRoot.RemoveFromHierarchy();
		m_wRoot = null;
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! Draws without power and outlines the visible window, for tests and setting up a combiner
	void SetDebug(bool ignorePower, bool outline)
	{
		m_bIgnorePower = ignorePower;
		m_bDebugOutline = outline;
	}

	//! First symbol of a type (null when none), for tests: e.g. the gun pipper's computed impact
	R3D_HUDSymbol FindSymbol(typename type)
	{
		foreach (R3D_HUDSymbol sym : m_aSymbols)
		{
			if (sym && sym.IsInherited(type))
				return sym;
		}
		return null;
	}

	//! Unit shown now (null when none), for tests
	R3D_HUDUnit GetActiveUnit()
	{
		return m_ActiveUnit;
	}

	//! One line about the HUD state (for tests and debugging)
	string DebugState()
	{
		if (!m_ActiveUnit || !m_Draw || !m_bShown)
			return "hidden";
		return string.Format("unit %1, fade %2, window %3 corners, %4 draw commands, %5 units/deg, boresight (%6, %7), ppu %8",
			m_ActiveUnit.m_sName, m_fFade, m_Draw.m_aClip.Count() / 2, m_Draw.m_aCommands.Count(), m_Draw.m_fPPD, m_Draw.m_vBore[0], m_Draw.m_vBore[1], m_Draw.m_fPPU);
	}

	//! Screen position (canvas units) of a world direction as the HUD projects it, for tests
	bool ProjectForTest(vector dir, out vector p)
	{
		if (!m_Draw)
			return false;
		return m_Draw.Proj(dir, p);
	}

	//! True when a screen point (canvas units) is inside the visible window, for tests
	bool InsideForTest(vector p)
	{
		return m_Draw && m_Draw.Inside(p);
	}

	//------------------------------------------------------------------------------------------------
	//! R3D_AircraftPresentationSystem, once a frame after the cameras
	void UpdateHUD(float timeSlice)
	{
		IEntity owner = GetOwner();
		if (!owner || owner.IsDeleted())
			return;
		if (!m_Data)
			m_Data = new R3D_AircraftFlightData(owner);

		m_ActiveUnit = null;
		vector cam[4];
		owner.GetWorld().GetCurrentCamera(cam);
		vector camModel = owner.CoordToLocal(cam[3]);
		float best = m_fViewRange;
		foreach (R3D_HUDUnit u : m_aUnits)
		{
			float dist = vector.Distance(camModel, u.m_vEye);
			if (dist < best)
			{
				best = dist;
				m_ActiveUnit = u;
			}
		}

		// the flight data only for the aircraft one sits in
		if (!m_ActiveUnit)
		{
			m_bDataLive = false;
			Show(false);
			return;
		}
		if (!m_bDataLive)
			m_Data.ResetHistory();
		m_bDataLive = true;
		m_Data.Update(timeSlice);

		if (!(m_bIgnorePower || m_Data.HasPower()) || m_fBrightness <= 0 || IsStowed(m_ActiveUnit, owner))
		{
			Show(false);
			return;
		}

		m_fFade = EyeboxFade(m_ActiveUnit, camModel);
		if (m_fFade <= 0 || !Prepare(owner, cam))
		{
			Show(false);
			return;
		}

		Show(true);
		m_Draw.m_aCommands.Clear();
		if (m_Draw.m_aClip.Count() < 6)
		{
			m_wCanvas.SetDrawCommands(m_Draw.m_aCommands);
			return;
		}
		foreach (R3D_HUDSymbol sym : m_aSymbols)
		{
			if (sym && sym.m_bEnabled)
				sym.Draw(m_Draw);
		}
		if (m_bDebugOutline)
			DrawOutline();
		m_wCanvas.SetDrawCommands(m_Draw.m_aCommands);
	}

	//------------------------------------------------------------------------------------------------
	//! Turn of the unit's glass bone from deployed (model space rotation, columns = turned model axes) and its pivot;
	//! false when the unit has no glass bone or the bone is not found
	bool GetGlassPose(R3D_HUDUnit u, IEntity owner, out vector rot[4])
	{
		if (u.m_sGlassBone.IsEmpty() || !owner)
			return false;
		Animation an = owner.GetAnimation();
		if (!an)
			return false;
		TNodeId id = an.GetBoneIndex(u.m_sGlassBone);
		if (id == -1)
			return false;
		an.GetBoneMatrix(id, rot);
		return true;
	}

	//! Degrees the glass is turned from deployed (rotation matrix angle)
	static float GlassAngle(vector rot[4])
	{
		float c = (rot[0][0] + rot[1][1] + rot[2][2] - 1) * 0.5;
		return Math.Acos(Math.Clamp(c, -1, 1)) * Math.RAD2DEG;
	}

	//! True when the unit's display is off for stowing: with a glass bone, while the glass is turned past
	//! m_fGlassHideAngle (so it swings in and out with the glass); otherwise while the stow signal is not 0
	bool IsStowed(R3D_HUDUnit u, IEntity owner = null)
	{
		vector rot[4];
		if (GetGlassPose(u, owner, rot))
			return GlassAngle(rot) > u.m_fGlassHideAngle;
		if (u.m_sStowSignal.IsEmpty() || !m_Data)
			return false;
		SignalsManagerComponent signals = m_Data.GetSignals();
		if (!signals)
			return false;
		int idx = signals.FindSignal(u.m_sStowSignal);
		return idx != -1 && signals.GetSignalValue(idx) > 0.001;
	}

	//------------------------------------------------------------------------------------------------
	//! 1 inside the eyebox, falling to 0 at m_fEyeboxFade outside it
	protected float EyeboxFade(R3D_HUDUnit u, vector camModel)
	{
		vector off = camModel - u.m_vEye;
		float excess;
		for (int i = 0; i < 3; i++)
			excess = Math.Max(excess, Math.AbsFloat(off[i]) - u.m_vEyebox[i] * 0.5);
		if (excess <= 0)
			return 1;
		if (u.m_fEyeboxFade <= 0)
			return 0;
		return Math.Clamp(1 - excess / u.m_fEyeboxFade, 0, 1);
	}

	//------------------------------------------------------------------------------------------------
	//! Creates the canvas when needed and fills the drawing context for this frame; false when it cannot draw
	protected bool Prepare(IEntity owner, vector cam[4])
	{
		if (!m_wRoot)
		{
			if (m_bLayoutFailed)
				return false;
			WorkspaceWidget ws = GetGame().GetWorkspace();
			if (!ws)
				return false;
			m_wRoot = ws.CreateWidgets(m_sLayout);
			if (!m_wRoot)
			{
				Print("R3D_HUDComponent: cannot load layout " + m_sLayout, LogLevel.WARNING);
				m_bLayoutFailed = true;
				return false;
			}
			m_wCanvas = CanvasWidget.Cast(m_wRoot.FindAnyWidget(m_sCanvasWidget));
			if (!m_wCanvas)
			{
				Print("R3D_HUDComponent: no CanvasWidget " + m_sCanvasWidget + " in " + m_sLayout, LogLevel.WARNING);
				m_wRoot.RemoveFromHierarchy();
				m_wRoot = null;
				m_bLayoutFailed = true;
				return false;
			}
			m_bShown = true;
		}
		if (!m_Draw)
			m_Draw = new R3D_HUDDraw();

		R3D_HUDDraw d = m_Draw;
		d.m_Owner = owner;
		d.m_Data = m_Data;
		d.m_World = owner.GetWorld();
		d.m_Workspace = GetGame().GetWorkspace();
		d.m_Unit = m_ActiveUnit;
		d.m_vCamPos = cam[3];
		d.m_vCamDir = cam[2];
		d.m_fYaw = m_ActiveUnit.m_fSymbolYaw;
		d.m_fPitch = m_ActiveUnit.m_fSymbolPitch;
		d.m_bGlassTurn = GetGlassPose(m_ActiveUnit, owner, d.m_aGlass);
		// the canvas draws in native screen pixels, whatever its unit size
		d.m_fPPU = 1;

		vector fwd = owner.VectorToParent(vector.Forward);
		d.m_vFwdH = Vector(fwd[0], 0, fwd[2]).Normalized();
		if (d.m_vFwdH.LengthSq() < 0.5)
			d.m_vFwdH = vector.Forward;

		// boresight and the glass axes on screen, from directions one degree apart
		vector right, up;
		if (!d.Proj(d.BodyDir(0, 0), d.m_vBore) || !d.Proj(d.BodyDir(1, 0), right) || !d.Proj(d.BodyDir(0, 1), up))
			return false;
		d.m_fPPD = vector.Distance(d.m_vBore, up);
		if (d.m_fPPD < 0.001)
			return false;
		d.m_vRight = (right - d.m_vBore).Normalized();
		d.m_vUp = (up - d.m_vBore).Normalized();

		// this canvas lies on top of the dark of high g and is not reached by its loss of colour: the symbols follow both
		float width, height;
		d.m_Workspace.GetScreenSize(width, height);
		float alpha = m_Color.A() * m_fBrightness * m_fFade * R3D_PilotGView.GetLightAt(d.m_vBore[0] / width, d.m_vBore[1] / height);
		float color = R3D_PilotGView.GetSaturation();
		float gray = (m_Color.R() * 0.299 + m_Color.G() * 0.587 + m_Color.B() * 0.114) * (1 - color);
		d.m_iColor = ARGBF(alpha, m_Color.R() * color + gray, m_Color.G() * color + gray, m_Color.B() * color + gray);
		d.m_fLineWidth = m_fLineWidth * GetGame().GetWorkspace().DPIScale(1) / d.m_fPPU;

		// visible window: the combiner as seen from the eye, inside the total field of view
		array<float> window = {};
		foreach (vector c : m_ActiveUnit.m_aCombiner)
		{
			vector wp = owner.CoordToParent(d.GlassPoint(c));
			vector toC = wp - cam[3];
			if (vector.Dot(toC, cam[2]) <= 0.01)
				return false;
			vector sp = d.m_Workspace.ProjWorldToScreenNative(wp, d.m_World) / d.m_fPPU;
			window.Insert(sp[0]);
			window.Insert(sp[1]);
		}
		array<float> field = {};
		float fh = m_ActiveUnit.m_vFieldOfView[0];
		float fv = m_ActiveUnit.m_vFieldOfView[1];
		float shift = m_ActiveUnit.m_fFieldOfViewShift;
		array<vector> corners = {d.Glass(-fh, shift - fv), d.Glass(fh, shift - fv), d.Glass(fh, shift + fv), d.Glass(-fh, shift + fv)};
		foreach (vector fc : corners)
		{
			field.Insert(fc[0]);
			field.Insert(fc[1]);
		}
		if (window.Count() >= 6)
			R3D_HUDDraw.ClipPolygon(window, field);
		else
			window = field;
		d.SetClip(window);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawOutline()
	{
		LineDrawCommand cmd = new LineDrawCommand();
		cmd.m_iColor = 0xffff00ff;
		cmd.m_fWidth = m_Draw.m_fLineWidth;
		cmd.m_Vertices = {};
		cmd.m_Vertices.Copy(m_Draw.m_aClip);
		cmd.m_bShouldEnclose = true;
		m_Draw.m_aCommands.Insert(cmd);
	}

	//------------------------------------------------------------------------------------------------
	protected void Show(bool show)
	{
		if (R3D_ControlPanelDialog.GetOpen())
			show = false;	// its symbols would lie on top of the panel's picture
		if (!m_wRoot)
		{
			m_bShown = false;
			return;
		}
		if (show == m_bShown)
			return;
		m_bShown = show;
		m_wRoot.SetVisible(show);
	}

}
