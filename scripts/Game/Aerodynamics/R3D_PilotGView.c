//! What a pilot sees of high g (Arma Reforger; the look, its mask and curves are Gemini's design): colour drains, the
//! picture goes dark from the outer edges inwards and comes back from the centre outwards. A flat black
//! full-screen picture with a mask, drawn twice, hidden while there is nothing to show, and the colour strength of the
//! game's own post-process.
class R3D_PilotGView
{
	protected static const ResourceName LAYOUT = "{8C1E5A7D30B65000}UI/layouts/HighG/R3D_HighG.layout";
	protected static const float TRANSITION = 0.8;	// "Transition width" in the layout
	protected static float s_fSaturation = 1;	// read by the game's desaturation effect, below
	protected static float s_fClosed, s_fOpacity;	// of the dark now on screen

	protected Widget m_wRoot;
	// Twice the same: the engine blends in linear light, where one layer looks about half as dark as the design
	protected ImageWidget m_wDark, m_wDark2;
	protected bool m_bFailed;

	void ~R3D_PilotGView()
	{
		Reset();
		if (m_wRoot)
			m_wRoot.RemoveFromHierarchy();
	}

	static float GetSaturation()
	{
		return s_fSaturation;
	}

	protected static void Reset()
	{
		s_fSaturation = 1;
		s_fClosed = 0;
		s_fOpacity = 0;
	}

	//! Light left (1 all, 0 none) at a place on the screen, 0 to 1 from its left and top edge. For widgets that lie on
	//! top of the dark, such as head-up symbols: the mask's formula without its small unevenness
	static float GetLightAt(float x, float y)
	{
		if (s_fOpacity <= 0)
			return 1;
		float dx = (x - 0.5) / 0.45;
		float dy = y - 0.57;
		if (dy < 0)
			dy = dy / 0.54;
		else
			dy = dy / 0.62;
		float lx = (x - 0.5) / 0.24;
		float ly = (y - 0.7) / 0.22;
		float r = Math.Sqrt(dx * dx + dy * dy) * (1 - 0.14 * Math.Pow(Math.E, -lx * lx - ly * ly));
		float mask = Math.Max(0, (Math.Pow(Math.E, -Math.Pow(r / 0.72, 1.75)) - 0.0536) / 0.9464);
		float edge = Math.Clamp((s_fClosed * (1 + TRANSITION) - mask) / TRANSITION, 0, 1);
		float light = 1 - s_fOpacity * edge * edge * (3 - 2 * edge);
		return light * light;	// two layers
	}

	//! sight: 1 full, 0 none. clear: 0 just come round after passing out, 1 clear
	void Show(float sight, float clear)
	{
		bool nothing = sight >= 1 && clear >= 1;
		if (nothing || !IsOwnView())
		{
			Reset();
			if (m_wRoot)
				m_wRoot.SetVisible(false);
			return;
		}
		if (!m_wRoot && (m_bFailed || !Create()))
			return;
		m_wRoot.SetVisible(true);
		// from high g: the dark edge closes in evenly, soft at first
		float lost = 1 - Math.Clamp(sight, 0, 1);
		float closed = lost;
		float opacity = 1 - Math.Pow(1 - Math.Clamp(lost / 0.3, 0, 1), 1.8);
		float color = Math.Pow(Math.Clamp(1 - lost / 0.88, 0, 1), 1.35);
		// coming round after passing out: opens again, colour last
		float dazed = 1 - Math.Clamp(clear, 0, 1);
		float closedDazed = 0.55 * dazed;
		float opacityDazed = 0.92 * (1 - Math.Pow(1 - dazed, 1.6));
		// both at once join without a step
		s_fSaturation = color * (0.12 + 0.88 * Math.Pow(1 - dazed, 1.1));
		closed = closed + closedDazed - closed * closedDazed;
		opacity = opacity + opacityDazed - opacity * opacityDazed;
		// the design has a straight edge 0.65 wide, the engine draws a smooth step: 0.8 wide with the same middle comes
		// closest, and the last term closes it fully
		closed = Math.Min(1, 0.9167 * closed + 0.0417 + 0.0417 * Math.Pow(closed, 6));
		s_fClosed = closed;
		s_fOpacity = opacity;
		m_wDark.SetMaskProgress(closed);
		m_wDark.SetOpacity(opacity);
		m_wDark2.SetMaskProgress(closed);
		m_wDark2.SetOpacity(opacity);
	}

	//! The player's own camera, not the Game Master's or a photo camera
	protected bool IsOwnView()
	{
		CameraManager cameras = GetGame().GetCameraManager();
		PlayerController player = GetGame().GetPlayerController();
		return cameras && player && player.GetPlayerCamera() && cameras.CurrentCamera() == player.GetPlayerCamera();
	}

	protected bool Create()
	{
		SCR_HUDManagerComponent hud = SCR_HUDManagerComponent.Cast(GetGame().GetHUDManager());
		if (!hud)
			return false;
		m_wRoot = hud.CreateLayout(LAYOUT, EHudLayers.BACKGROUND);
		if (!m_wRoot)
			return false;
		m_wDark = ImageWidget.Cast(m_wRoot.FindAnyWidget("Dark"));
		m_wDark2 = ImageWidget.Cast(m_wRoot.FindAnyWidget("Dark2"));
		if (m_wDark && m_wDark2)
			return true;
		m_bFailed = true;
		m_wRoot.RemoveFromHierarchy();
		m_wRoot = null;
		return false;
	}
}

//! The game already has one colour effect on the player's camera for blood loss: high g goes through the same one, so there
//! is no second pass and the stronger of the two never hides the other
modded class SCR_DesaturationEffect
{
	override protected void AddDesaturationEffect()
	{
		super.AddDesaturationEffect();
		float highG = R3D_PilotGView.GetSaturation();
		if (highG >= 1 || !m_BloodHZ)
			return;		// without blood the game does not set its own value again
		s_fSaturation = s_fSaturation * highG;
		s_bEnableSaturation = true;
	}
}
