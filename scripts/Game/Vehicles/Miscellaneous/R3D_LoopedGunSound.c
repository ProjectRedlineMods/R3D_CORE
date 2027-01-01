class R3D_LoopedGunSoundClass: ScriptGameComponentClass {}

class R3D_LoopedGunSound : ScriptGameComponent
{	
	[Attribute()]
	protected int m_iWeaponIndex;
	
	[Attribute()]
	protected float m_fSignalReleaseDelay;

	[Attribute("0", UIWidgets.CheckBox, "The aircraft has a second recording for listeners inside it: they get the signals VehicleFireIn and VehicleFireInReleased in place of VehicleFire and VehicleFireReleased")]
	protected bool m_bInsideSignals;
	
	private SignalsManagerComponent m_WeaponSignalsManager;
	protected BaseMuzzleComponent m_Muzzle = null;
	private int m_iPreviousAmmoCount = 0;
	private int m_iWeaponSignal = -1;
	private int m_iWeaponWasFiringSignal = -1;
	private int m_iInsideSignal = -1;
	private int m_iInsideWasFiringSignal = -1;
	// ms, tick counts, kept whole: a float is too coarse for them once the PC has been on for some hours
	private int m_iLastFireTime;
	private int m_iReleaseTime;
	private bool m_bFired;			// has fired at all: the two times above are set
	private bool m_bWasFiring = false;
	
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
			bool inside;
			if (m_bInsideSignals && (vehicleFire || didRelease))
				inside = R3D_OutsideMuffle.IsLocalPlayerInside(SCR_EntityHelper.GetMainParent(owner, true));
			m_WeaponSignalsManager.SetSignalValue(m_iWeaponSignal, (int)(vehicleFire && !inside));
			m_WeaponSignalsManager.SetSignalValue(m_iWeaponWasFiringSignal, (int)(didRelease && !inside));
			if (m_bInsideSignals)
			{
				m_WeaponSignalsManager.SetSignalValue(m_iInsideSignal, (int)(vehicleFire && inside));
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