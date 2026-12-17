[BaseContainerProps()]
class ADM_LandingGear: Managed
{
	[Attribute(params: "0 inf")]
	float m_fDragArea;
	
	[Attribute(params: "0 inf")]
	float m_fDragCoefficient;
	
	[Attribute()]
	string m_sSignal;
	
	int m_iSignalIndex = -1;
	
	[Attribute()]
	ref PointInfo m_vPosition;
	
	[Attribute(defvalue: "90")]
	float m_fRotationAngle;
	
	[Attribute(defvalue: "10")]
	float m_fRotationRate;

	[Attribute(defvalue: "0", desc: "Wheels of the vehicle's VehicleWheeledSimulation within this distance (m) of Position belong to this gear: they stop carrying the vehicle as the gear retracts (their radius shrinks with the gear), so a gear raised on the ground lets the vehicle settle onto its belly. 0 = the wheels are not touched", params: "0 inf")]
	float m_fWheelPickRadius;

	ref array<int> m_aWheelIdx;
	ref array<float> m_aWheelRadius;
	bool m_bWheelsShrunk;
}