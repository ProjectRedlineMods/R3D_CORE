//! What a radar or launcher does to an aircraft, the most urgent last
enum R3D_ERadarWarning
{
	NONE,
	SEARCH,		//!< a radar sweeps over the aircraft
	TRACK,		//!< a radar follows it
	LOCK,		//!< a radar has locked on to it
	INCOMING	//!< a guided projectile is on its way to it
}

//! For any mod with a ground radar or a guided launcher: tell the aircraft what your system does to it.
//! Server only. Call it again while it lasts, e.g. every second:
//!   R3D_RadarWarning.Report(aircraft, launcher, R3D_ERadarWarning.LOCK);
//! Each call holds for `seconds`; the warning ends by itself when the calls stop. An aircraft without a warning receiver
//! ignores it. See docs/RADAR.md, also for how to call it without making your mod depend on R3D_CORE.
class R3D_RadarWarning : Managed
{
	//! aircraft: the entity or any part of it. source: your radar, launcher or projectile. strength: 0..1, how loud (1: close);
	//! below 0: worked out from the distance. Returns true when a receiver took it.
	static bool Report(IEntity aircraft, IEntity source, R3D_ERadarWarning level, float strength = -1, float seconds = 3)
	{
		if (!aircraft || !source || level <= R3D_ERadarWarning.NONE || level > R3D_ERadarWarning.INCOMING || !Replication.IsServer())
			return false;
		R3D_RadarWarningReceiverComponent receiver = R3D_RadarWarningReceiverComponent.Of(aircraft);
		return receiver && receiver.Hear(source, level, strength, seconds);
	}
}

//! Server settings. Defaults here; a server owner overrides any of them in $profile:R3D/Radar.json, e.g.
//! { "incomingWarning": false }
class R3D_RadarSettings
{
	static const string FILE = "$profile:R3D/Radar.json";

	//! Warn of guided projectiles in flight from any mod. The server cannot tell what guides them, so heat seekers count too.
	bool m_bIncomingWarning = true;
	float m_fIncomingRange = 3000;	// metres from the aircraft

	protected static ref R3D_RadarSettings s_Instance;

	static R3D_RadarSettings Get()
	{
		if (!s_Instance)
		{
			s_Instance = new R3D_RadarSettings();
			s_Instance.Load();
		}
		return s_Instance;
	}

	protected void Load()
	{
		if (!FileIO.FileExists(FILE))
			return;
		JsonLoadContext ctx = new JsonLoadContext();
		if (!ctx.LoadFromFile(FILE))
		{
			Print("R3D_RadarSettings: cannot read " + FILE, LogLevel.WARNING);
			return;
		}
		ctx.ReadValue("incomingWarning", m_bIncomingWarning);
		ctx.ReadValue("incomingRange", m_fIncomingRange);
		m_fIncomingRange = Math.Clamp(m_fIncomingRange, 0, 6000);
		Print(string.Format("R3D_RadarSettings: %1 read: incoming warning %2, range %3 m", FILE, m_bIncomingWarning, m_fIncomingRange), LogLevel.NORMAL);
	}
}
