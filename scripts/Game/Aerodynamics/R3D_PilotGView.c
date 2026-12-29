//! What a pilot sees of high g (Arma Reforger; the look, its mask and curves are Gemini's design): colour drains, the
//! picture goes dark from the outer edges inwards and comes back from the centre outwards. One flat black
//! full-screen picture with a mask, hidden while there is nothing to show, and the colour strength of the game's own
//! post-process.
class R3D_PilotGView
{
	protected static const ResourceName LAYOUT = "{8C1E5A7D30B65000}UI/layouts/HighG/R3D_HighG.layout";
	protected static float s_fSaturation = 1;	// read by the game's desaturation effect, below

	protected Widget m_wRoot;
	protected ImageWidget m_wDark;
	protected bool m_bFailed;

	void ~R3D_PilotGView()
	{
		s_fSaturation = 1;
		if (m_wRoot)
			m_wRoot.RemoveFromHierarchy();
	}

	static float GetSaturation()
	{
		return s_fSaturation;
	}

	//! sight: 1 full, 0 none. clear: 0 just come round after passing out, 1 clear
	void Show(float sight, float clear)
	{
		bool nothing = sight >= 1 && clear >= 1;
		if (nothing || !IsOwnView())
		{
			s_fSaturation = 1;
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
		m_wDark.SetMaskProgress(closed + closedDazed - closed * closedDazed);
		m_wDark.SetOpacity(opacity + opacityDazed - opacity * opacityDazed);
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
		if (m_wDark)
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
