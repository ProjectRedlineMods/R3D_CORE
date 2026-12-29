[BaseContainerProps()]
class ADM_ControlSurface
{
	[Attribute("", UIWidgets.ComboBox, "", "", ParamEnumArray.FromEnum(ADM_InputType))]
	ADM_InputType m_Type;
	
	[Attribute()]
	bool m_bInvertInput;
	
	[Attribute(desc: "Automatically return to zero when no input", defvalue: "1")]
	bool m_bAutoZero;
	
	[Attribute(params: "0 1", desc: "Width of control surface in terms of % chord")]
	float m_fChordPercent;
	
	// degrees
	[Attribute(desc: "degrees")]
	float m_fMinAngle;
	
	// degrees
	[Attribute(desc: "degrees")]
	float m_fMaxAngle;
	
	[Attribute(desc: "degrees/sec")]
	float m_fMaxActuationRate;
	
	[Attribute("0", UIWidgets.EditBox, "Trim the aircraft starts with, and goes back to with the trim reset key: the angle that holds level flight at cruise speed with the stick released", "")]
	float m_fStartTrim;
	
	[Attribute()]
	string m_sSignal;
	
	int m_iSignalIndex = -1;
	bool m_bWritesSignal = true;	// false when a later surface writes the same signal (see ADM_FixedWingSimulation)
	float m_fCurAngle = 0;
	float m_fZeroAngle = 0; // zero input angle, trim
	bool m_bAutopilot;	// the autopilot has the stick: it steers from 0 and the trim waits for the player
	bool m_bStickFromTrim;	// a player flies: the stick deflects the surface from its trimmed angle (see Update)
	protected float m_fTrimReference;	// trimmed angle when the trim modifier was pressed
	
	void ResetZeroAngle()
	{
		m_fZeroAngle = Math.Clamp(m_fStartTrim, m_fMinAngle, m_fMaxAngle);
	}

	//! Trim as a share of the limit on its side, -1..1 with the sign of the stick's input
	void SetTrim(float share)
	{
		if (m_bInvertInput)
			share *= -1;
		float limit = m_fMaxAngle;
		if (share < 0)
			limit = m_fMinAngle;
		m_fZeroAngle = Math.Clamp(Math.AbsFloat(share), 0, 1) * limit;
	}
	
	void Update(float timeSlice, float input, bool trim = false, float trimAdjVel = 1)
	{
		if (m_bInvertInput)
			input *= -1;
		
		float targetAngle = m_fMaxAngle;
		if (input < 0)
			targetAngle = m_fMinAngle;
		
		targetAngle *= Math.AbsFloat(input);
		
		if (input == 0 && m_bAutoZero && !m_bAutopilot)
			targetAngle = m_fZeroAngle;
		
		if (input == 0 && !m_bAutoZero)
			targetAngle = m_fCurAngle;
		
		// A stick that is a little off centre asks for a little more or less than the trimmed angle. Counted from 0, the
		// slightest movement of an analog stick dropped all the trim. Full stick is the full angle either way.
		// While the trim modifier moves the trim, the angle it had before stays the reference: following the moving trim
		// would feed back, and dropping it would pull the trim back the moment the modifier is pressed.
		if (!trim || input == 0)
			m_fTrimReference = m_fZeroAngle;
		if (input != 0 && m_bAutoZero && m_bStickFromTrim)
			targetAngle += m_fTrimReference * (1 - Math.AbsFloat(input));

		// trim moves the neutral angle only while the stick is deflected: with the stick released and the trim still
		// held, moving both by the same step never closed the gap, and the trim ran away to its limit
		bool trimming = trim && input != 0;
		float delta = m_fMaxActuationRate*timeSlice;
		if (trimming)
			delta *= trimAdjVel;
		
		float error = targetAngle - m_fCurAngle;
		if (delta > Math.AbsFloat(error))
			delta = Math.AbsFloat(error);
		
		if (error < 0)
			delta *= -1;
		
		if (trimming)
		{
			m_fZeroAngle += delta;
			m_fZeroAngle = Math.Clamp(m_fZeroAngle, m_fMinAngle, m_fMaxAngle);
		}
		 
		m_fCurAngle += delta;
		m_fCurAngle = Math.Clamp(m_fCurAngle, m_fMinAngle, m_fMaxAngle);
	}
	
	static const float TRIM_SWITCH_TIME = 5;	// s a held trim switch takes from neutral to the larger limit

	//! Trim switch: moves the neutral angle, whatever the stick does. trim -1..1 in the direction of the stick's input
	void MoveTrim(float trim, float timeSlice)
	{
		if (m_bInvertInput)
			trim *= -1;
		m_fZeroAngle = Math.Clamp(m_fZeroAngle + trim * Math.Max(Math.AbsFloat(m_fMinAngle), Math.AbsFloat(m_fMaxAngle)) / TRIM_SWITCH_TIME * timeSlice, m_fMinAngle, m_fMaxAngle);
	}

	float GetAngle()
	{
		return m_fCurAngle;
	}
	
	// Control surfaces essentially change the camberline of the airfoil, resulting in a new AoA.
	float GetDeltaAoA(ADM_WingSection curSection, float deflectionAngle, float angleOfAttack) 
	{
		float dy = m_fChordPercent * Math.Tan(deflectionAngle * Math.DEG2RAD);
		float dAoA = Math.Atan2(dy, 1) * Math.RAD2DEG;
		
		return dAoA;
	}
	
	float GetDeltaCL(ADM_WingSection curSection, float deflectionAngle, float angleOfAttack)
	{
		return 0;
	}
	
	float GetDeltaCD(ADM_WingSection curSection, float deflectionAngle, float angleOfAttack)
	{
		return 0;
	}
}

[BaseContainerProps()]
class ADM_ControlSurfaceDragDevice: ADM_ControlSurface
{
	[Attribute(uiwidget: UIWidgets.CurveDialog, params: "90 4 0 -2")]
	ref Curve m_vDragCurve;
	
	override float GetDeltaCD(ADM_WingSection curSection, float deflectionAngle, float angleOfAttack)
	{
		//float range = m_fMaxAngle - m_fMinAngle;
		//float posInRange = m_fMinAngle + deflectionAngle;
		
		return LegacyCurve.Curve(ECurveType.CurveProperty2D, deflectionAngle, m_vDragCurve)[1];
	}
}


//! A flap adds lift at the same angle of attack (camber; a Fowler flap also adds area), from its lift curve: the
//! section's maximum lift rises by about that much. Its stall comes only a little earlier: m_fStallDrop shifts the
//! section's curves by up to that many degrees (adding a little lift before the stall too). The other surfaces turn their
//! whole deflection into angle of attack; for a flap that made the flapped section stall several degrees sooner than a
//! clean one (5 deg at half flap on one transport), so flaps cut the stall margin. The added lift stays past the stall.
[BaseContainerProps()]
class ADM_ControlSurfaceFlap: ADM_ControlSurfaceDragDevice
{
	[Attribute(uiwidget: UIWidgets.CurveDialog, params: "90 4 0 -2", desc: "Lift added to the section by the flap against its deflection, degrees (a 2D coefficient: the wing's aspect-ratio factor applies to it)")]
	ref Curve m_vLiftCurve;

	[Attribute("2", desc: "Degrees by which the section stalls earlier at full deflection (in proportion below it)")]
	float m_fStallDrop;

	override float GetDeltaAoA(ADM_WingSection curSection, float deflectionAngle, float angleOfAttack)
	{
		if (m_fMaxAngle <= 0)
			return 0;
		return m_fStallDrop * Math.Clamp(deflectionAngle / m_fMaxAngle, 0, 1);
	}

	override float GetDeltaCL(ADM_WingSection curSection, float deflectionAngle, float angleOfAttack)
	{
		return LegacyCurve.Curve(ECurveType.CurveProperty2D, deflectionAngle, m_vLiftCurve)[1];
	}
}