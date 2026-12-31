class R3D_StallWarningComponentClass : ScriptComponentClass
{
}

//! Warns the crew before the wing stalls: the cockpit shakes, then a tone beeps, faster the closer it gets. Local only.
//! Also holds how close to the stall the stick lets a player with keys or a mouse pull (R3D_StallGuard).
//! The margin is the simulation's: degrees of angle of attack the main wing has left.
class R3D_StallWarningComponent : ScriptComponent
{
	[Attribute("6", UIWidgets.EditBox, "The cockpit starts to shake with this many degrees left before the stall (0: no shake)")]
	float m_fShakeMargin;

	[Attribute("1", UIWidgets.EditBox, "Strength of the shake at the stall")]
	float m_fShake;

	[Attribute("4", UIWidgets.EditBox, "The tone starts with this many degrees left before the stall")]
	float m_fToneMargin;

	[Attribute("SOUND_R3D_STALLWARNING", UIWidgets.EditBox, "SoundComponent event of one beep (R3D_RadarWarning.acp has one); empty: no tone")]
	string m_sToneSound;

	[Attribute("0.4", UIWidgets.EditBox, "Seconds between beeps when the tone starts; a third of it at the stall")]
	float m_fToneRepeat;

	[Attribute("3", UIWidgets.EditBox, "Keyboard and mouse: the stick stops this many degrees before the stall (player setting, on by default)")]
	float m_fGuardMargin;

	[Attribute("0.6", UIWidgets.EditBox, "Keyboard and mouse: about how far back (0..1) the stick gets there in cruise; the guard learns the rest in flight")]
	float m_fGuardReach;

	[Attribute("-1", UIWidgets.EditBox, "Elevator input that raises the nose: 1 or -1")]
	int m_iPullSign;

	[Attribute("100", UIWidgets.EditBox, "No warning below this speed, km/h")]
	float m_fMinSpeed;

	static const float GUARD_LOAD = 0.95;		// share of the g limit the guard allows
	static const float DEGREES_PER_G = 3.5;		// about, for the airplanes so far, up to EASE_SPEED
	static const float EASE_SPEED = 600;		// km/h

	protected ADM_FixedWingSimulation m_Sim;
	protected R3D_AircraftOverstressComponent m_Overstress;
	protected SoundComponent m_Sound;
	protected float m_fNextTone;
	protected float m_fNextShake;
	protected float m_fNextAboard;
	protected bool m_bAboard;

	override void OnPostInit(IEntity owner)
	{
		if (!System.IsConsoleApp())
			SetEventMask(owner, EntityEvent.INIT | EntityEvent.FRAME);
	}

	override void EOnInit(IEntity owner)
	{
		m_Sim = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
		m_Overstress = R3D_AircraftOverstressComponent.Cast(owner.FindComponent(R3D_AircraftOverstressComponent));
		m_Sound = SoundComponent.Cast(owner.FindComponent(SoundComponent));
	}

	//! Degrees a player with keys or a mouse can still pull: to the guard's margin before the stall, or to the airframe's g limit
	//! rollExtra: degrees kept free on top for the next roll key (R3D_StallGuard.HoldRoll)
	float GetSpare(float rollExtra = 0)
	{
		if (!m_Sim)
			return 1000;
		float spare = m_Sim.GetWingStallMargin() - m_fGuardMargin - rollExtra;
		if (m_Overstress && m_Overstress.GetGLimit() > 0)
			spare = Math.Min(spare, (m_Overstress.GetGLimit() * GUARD_LOAD - m_Sim.GetLoadFactor()) * DEGREES_PER_G * GetSpeedShare());
		return spare;
	}

	//! Degrees of the margin the roll takes now
	float GetRollCost()
	{
		if (!m_Sim)
			return 0;
		return m_Sim.GetRollStallCost();
	}

	//! 1 up to EASE_SPEED, less above it: lift and the quickness of the nose grow with the square of the speed
	float GetSpeedShare()
	{
		Physics physics = GetOwner().GetPhysics();
		if (!physics)
			return 1;
		float share = EASE_SPEED / Math.Max(physics.GetVelocity().Length() * 3.6, EASE_SPEED);
		return share * share;
	}

	//! How much of the lift the wing could give at this speed the g limit allows, 0..1
	float GetLoadShare()
	{
		if (!m_Sim || !m_Overstress || m_Overstress.GetGLimit() <= 0)
			return 1;
		float most = m_Sim.GetLoadFactor() + (m_Sim.GetWingStallMargin() + m_Sim.GetRollStallCost() - m_fGuardMargin) / (DEGREES_PER_G * GetSpeedShare());
		return Math.Clamp(m_Overstress.GetGLimit() * GUARD_LOAD / Math.Max(most, 0.1), 0.2, 1);
	}

	//! How fast the turn of the aircraft changes the degrees left, degrees a second, negative towards the stall: the pitch rate less the
	//! part that turns the flight path (load factor and gravity). Early and smooth; the roll of the aircraft is not in it.
	float GetSpareRate()
	{
		Physics physics = GetOwner().GetPhysics();
		if (!m_Sim || !physics)
			return 0;
		float speed = Math.Max(physics.GetVelocity().Length(), 15);
		float noseUp = -GetOwner().VectorToLocal(physics.GetAngularVelocity())[0];
		return (9.81 * (m_Sim.GetLoadFactor() - GetOwner().GetTransformAxis(1)[1]) / speed - noseUp) * Math.RAD2DEG;
	}

	//! Degrees of angle of attack the main wing has left; 1000 below the speed the warning starts at
	float GetMargin()
	{
		if (!m_Sim || !GetOwner().GetPhysics() || GetOwner().GetPhysics().GetVelocity().Length() * 3.6 < m_fMinSpeed)
			return 1000;
		return m_Sim.GetWingStallMargin();
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		if (now >= m_fNextAboard)
		{
			m_fNextAboard = now + 0.5;
			IEntity player = SCR_PlayerController.GetLocalControlledEntity();
			m_bAboard = player && CompartmentAccessComponent.GetVehicleIn(player) == owner;
		}
		if (!m_bAboard || !m_Sim || !owner.GetPhysics() || owner.GetPhysics().GetVelocity().Length() * 3.6 < m_fMinSpeed)
			return;
		float margin = m_Sim.GetWingStallMargin();
		if (margin < m_fShakeMargin && now >= m_fNextShake)
		{
			m_fNextShake = now + 0.1;
			float strength = m_fShake * Math.Clamp(1 - margin / m_fShakeMargin, 0.15, 1.5);
			SCR_CameraShakeManagerComponent.AddCameraShake(strength, strength, 0.03, 0.08, 0.08);
		}
		if (margin < m_fToneMargin && now >= m_fNextTone && m_Sound && !m_sToneSound.IsEmpty())
		{
			m_fNextTone = now + m_fToneRepeat * Math.Clamp(margin / m_fToneMargin, 0.33, 1);
			m_Sound.SoundEvent(m_sToneSound);
		}
	}
}
