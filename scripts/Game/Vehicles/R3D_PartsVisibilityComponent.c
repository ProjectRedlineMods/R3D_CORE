[ComponentEditorProps(category: "R3D/Aircraft", description: "Hides the aircraft's separate visual parts while it is a wreck, and at the distance where the hull's last LOD shows the whole aircraft")]
class R3D_PartsVisibilityComponentClass : R3D_AircraftFrameComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! For an aircraft built from a hull model and separate visual parts in slots.
//! - Wreck: the wreck model replaces only the hull, so the parts would stay floating around it. They are hidden while
//!   the aircraft is destroyed and shown again after a repair.
//! - Distance: the hull's last LOD is the whole aircraft with propellers and wheels, so the parts would be drawn twice.
//!   They are hidden from the on-screen size at which the hull changes to that LOD (distance times the tangent of half
//!   the camera's vertical field of view, so it also holds when zoomed in).
//! Purely visual and decided on each machine that draws the aircraft; a dedicated server skips it.
class R3D_PartsVisibilityComponent : R3D_AircraftFrameComponent
{
	[Attribute(desc: "SlotManagerComponent slots hidden on the wreck and at distance")]
	protected ref array<string> m_aSlots;

	[Attribute(desc: "SlotManagerComponent slots hidden at distance only (parts the wreck handles itself, such as the propellers)")]
	protected ref array<string> m_aFarOnlySlots;

	[Attribute("0", UIWidgets.EditBox, "Distance in metres times tan(half the vertical field of view) beyond which the parts are hidden; 0 never hides them at distance")]
	protected float m_fFarSize;

	protected SlotManagerComponent m_Slots;
	protected SCR_DamageManagerComponent m_Damage;
	protected bool m_bHidden;
	protected bool m_bFar;
	protected float m_fTimer;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp())
			return;
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	//! true while the parts are hidden because the hull's whole-aircraft LOD is showing
	bool IsFar()
	{
		return m_bFar;
	}

	//------------------------------------------------------------------------------------------------
	protected bool CheckFar(IEntity owner)
	{
		// a picture-in-picture sight draws the world again with its own zoom: keep the parts for it
		if (m_fFarSize <= 0 || SCR_2DPIPSightsComponent.IsPIPActive())
			return false;
		CameraManager cameras = GetGame().GetCameraManager();
		if (!cameras)
			return false;
		CameraBase camera = cameras.CurrentCamera();
		if (!camera)
			return false;
		float size = vector.Distance(camera.GetOrigin(), owner.GetOrigin()) * Math.Tan(camera.GetVerticalFOV() * 0.5 * Math.DEG2RAD);
		// shown again a little closer than hidden, so the parts do not flicker on the limit
		if (m_bFar)
			return size > m_fFarSize * 0.95;
		return size > m_fFarSize;
	}

	//------------------------------------------------------------------------------------------------
	protected void Show(array<string> slots, bool show)
	{
		foreach (string name : slots)
		{
			EntitySlotInfo slot = m_Slots.GetSlotByName(name);
			if (!slot)
				continue;
			IEntity part = slot.GetAttachedEntity();
			if (!part)
				continue;
			if (show)
				part.SetFlags(EntityFlags.VISIBLE, true);
			else
				part.ClearFlags(EntityFlags.VISIBLE, true);
		}
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		m_fTimer -= timeSlice;
		if (m_fTimer > 0)
			return;
		m_fTimer = 0.1;
		if (!m_Slots)
			m_Slots = SlotManagerComponent.Cast(owner.FindComponent(SlotManagerComponent));
		if (!m_Damage)
			m_Damage = SCR_DamageManagerComponent.Cast(owner.FindComponent(SCR_DamageManagerComponent));
		if (!m_Slots || !m_Damage)
			return;

		bool wasFar = m_bFar;
		m_bFar = CheckFar(owner);
		bool hide = m_bFar || m_Damage.GetState() == EDamageState.DESTROYED;
		// every pass while hidden: a part's entity can arrive after the aircraft does
		if (m_aSlots && (hide || m_bHidden))
			Show(m_aSlots, !hide);
		if (m_aFarOnlySlots && (m_bFar || wasFar))
			Show(m_aFarOnlySlots, !m_bFar);
		m_bHidden = hide;
	}
}
