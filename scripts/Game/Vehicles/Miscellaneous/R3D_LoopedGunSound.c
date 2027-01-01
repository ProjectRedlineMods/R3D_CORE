class R3D_LoopedGunSoundClass: ScriptGameComponentClass {}

class R3D_LoopedGunSound : ScriptGameComponent
{	
	[Attribute()]
	protected int m_iWeaponIndex;
	
	[Attribute()]
	protected float m_fSignalReleaseDelay;

	[Attribute("0", UIWidgets.CheckBox, "The aircraft has a second recording for listeners inside it: they get the signals VehicleFireIn and VehicleFireInReleased in place of VehicleFire and VehicleFireReleased")]
	protected bool m_bInsideSignals;

	[Attribute("0", UIWidgets.EditBox, "Distance from the camera (m) at which the far recording starts to take over from the near one. The sound project gets their volumes as the signals VehicleFireNear and VehicleFireFar", "0 10000 1")]
	protected float m_fFarStart;

	[Attribute("0", UIWidgets.EditBox, "Distance from the camera (m) from which only the far recording is heard. 0 = the weapon has no far recording", "0 10000 1")]
	protected float m_fFarEnd;

	[Attribute("0", UIWidgets.CheckBox, "Start and stop the sound as late as it takes to reach the camera. For a loop, in place of speedOfSoundSimulation in the sound project: that delays the start only, so from far away a short burst is cut off before it is heard")]
	protected bool m_bTravelTime;
	
	private SignalsManagerComponent m_WeaponSignalsManager;
	protected BaseMuzzleComponent m_Muzzle = null;
	private int m_iPreviousAmmoCount = 0;
	private int m_iWeaponSignal = -1;
	private int m_iWeaponWasFiringSignal = -1;
	private int m_iInsideSignal = -1;
	private int m_iInsideWasFiringSignal = -1;
	private int m_iNearSignal = -1;
	private int m_iFarSignal = -1;
	// ms, tick counts, kept whole: a float is too coarse for them once the PC has been on for some hours
	private int m_iLastFireTime;
	private int m_iReleaseTime;
	private bool m_bFired;			// has fired at all: the two times above are set
	private bool m_bWasFiring = false;
	protected const float SPEED_OF_SOUND = 343;
	protected ref array<int> m_aChanges = {};	// ms, when the firing started and stopped in turn, oldest first
	protected bool m_bFirstIsStop;			// the oldest entry is a stop
	
	override event protected void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
				
		m_WeaponSignalsManager = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		FindMuzzle(owner);
				
		// sound only: nothing to do on a dedicated server
		if (RplSession.Mode() == RplMode.Dedicated)
			return;

		// Every machine that plays the sound works the signals out itself from the weapon's replicated ammo count
		// (local signals, ticking on remote proxies too). The replicated MP signals used before (0.1 threshold,
		// 1/30 blend) never reached the pilot's client in a multiplayer test: the gun fired, but its loop and tail
		// stayed silent there.
		if (m_WeaponSignalsManager)
		{
			m_iWeaponSignal = m_WeaponSignalsManager.AddOrFindSignal("VehicleFire", 0);
			m_iWeaponWasFiringSignal = m_WeaponSignalsManager.AddOrFindSignal("VehicleFireReleased", 0);
			if (m_bInsideSignals)
			{
				m_iInsideSignal = m_WeaponSignalsManager.AddOrFindSignal("VehicleFireIn", 0);
				m_iInsideWasFiringSignal = m_WeaponSignalsManager.AddOrFindSignal("VehicleFireInReleased", 0);
			}
			if (m_fFarEnd > m_fFarStart)
			{
				m_iNearSignal = m_WeaponSignalsManager.AddOrFindSignal("VehicleFireNear", 1);
				m_iFarSignal = m_WeaponSignalsManager.AddOrFindSignal("VehicleFireFar", 0);
			}
		}
				
		SetEventMask(owner, EntityEvent.FRAME);
	}
	
	//! The muzzle sits on the weapon entity itself or inside its WeaponComponent (weapons built on
	//! Cannon_base, such as the GSh-30-2); a weapon's muzzle can also arrive after OnPostInit, so it is looked up again
	//! each frame until found
	protected void FindMuzzle(IEntity owner)
	{
		m_Muzzle = BaseMuzzleComponent.Cast(owner.FindComponent(BaseMuzzleComponent));
		if (!m_Muzzle)
		{
			BaseWeaponComponent weapon = BaseWeaponComponent.Cast(owner.FindComponent(BaseWeaponComponent));
			if (weapon)
				m_Muzzle = weapon.GetCurrentMuzzle();
		}
		if (m_Muzzle)
			m_iPreviousAmmoCount = m_Muzzle.GetAmmoCount();
	}

	override event protected bool OnTicksOnRemoteProxy() 
	{
		return true;	// observers and a pilot who does not own the weapon hear it too
	}
	
	protected float CameraDistance(IEntity owner)
	{
		vector camera[4];
		owner.GetWorld().GetCurrentCamera(camera);
		return vector.Distance(camera[3], owner.GetOrigin());
	}

	//! Blend of the near and the far recording by the distance to the camera. Linear: both hold the same rounds at
	//! the same moments, so they add up in step and an equal power blend would be louder halfway
	protected void BlendDistance(float distance)
	{
		float far = Math.Clamp((distance - m_fFarStart) / (m_fFarEnd - m_fFarStart), 0, 1);
		m_WeaponSignalsManager.SetSignalValue(m_iNearSignal, 1 - far);
		m_WeaponSignalsManager.SetSignalValue(m_iFarSignal, far);
	}

	//! What the camera hears now is what the weapon did distance / speed of sound ago
	protected void Travel(int now, float distance, inout bool firing, out bool released)
	{
		bool last = m_bFirstIsStop == (m_aChanges.Count() % 2 == 0);	// state after the newest entry
		if (firing != last)
			m_aChanges.Insert(now);
		int delay = distance / SPEED_OF_SOUND * 1000;	// whole before it meets the tick count
		int then = now - delay;
		while (m_aChanges.Count() > 1 && m_aChanges[1] <= then)
		{
			m_aChanges.RemoveOrdered(0);
			m_bFirstIsStop = !m_bFirstIsStop;
		}
		firing = false;
		released = false;
		if (m_aChanges.IsEmpty())
			return;
		bool arrived = m_aChanges[0] <= then;
		firing = arrived != m_bFirstIsStop;
		released = arrived && m_bFirstIsStop && then - m_aChanges[0] < m_fSignalReleaseDelay;
	}
	
	override event protected void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		if (!m_Muzzle)
			FindMuzzle(owner);
		
		if (m_Muzzle && m_WeaponSignalsManager) 
		{
			int currentAmmoCount = m_Muzzle.GetAmmoCount();
			int deltaAmmo = currentAmmoCount - m_iPreviousAmmoCount;
			
			int now = System.GetTickCount();
			bool vehicleFire = deltaAmmo < 0 || (m_bFired && now - m_iLastFireTime < 150);
			bool vehicleFireReleased = !vehicleFire && m_bWasFiring;
			if (vehicleFireReleased)
			{
				m_iReleaseTime = now;
			}
			
			bool didRelease = m_bFired && !vehicleFire && now - m_iReleaseTime < m_fSignalReleaseDelay && now - m_iLastFireTime > 50;
			bool firing = vehicleFire;
			if (m_bTravelTime || m_iFarSignal != -1)
			{
				float distance = CameraDistance(owner);
				if (m_bTravelTime)
					Travel(now, distance, firing, didRelease);
				if (m_iFarSignal != -1 && (firing || didRelease))
					BlendDistance(distance);
			}
			bool inside;
			if (m_bInsideSignals && (firing || didRelease))
				inside = R3D_OutsideMuffle.IsLocalPlayerInside(SCR_EntityHelper.GetMainParent(owner, true));
			m_WeaponSignalsManager.SetSignalValue(m_iWeaponSignal, (int)(firing && !inside));
			m_WeaponSignalsManager.SetSignalValue(m_iWeaponWasFiringSignal, (int)(didRelease && !inside));
			if (m_bInsideSignals)
			{
				m_WeaponSignalsManager.SetSignalValue(m_iInsideSignal, (int)(firing && inside));
				m_WeaponSignalsManager.SetSignalValue(m_iInsideWasFiringSignal, (int)(didRelease && inside));
			}
			
			if (deltaAmmo < 0)
			{
				m_iLastFireTime = now;
				m_bFired = true;
			}
				
			m_iPreviousAmmoCount = currentAmmoCount;
			m_bWasFiring = vehicleFire;
		}
	}
}