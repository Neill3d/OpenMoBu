
/**	\file	boxRBF.cxx
*	Definition of a RBF Interpolator box class.
*	Based of jsRadial - https://github.com/scorza/jsRadial
*
*	Sergei Solokhin (Neill3d) 2018-2026
*/

//--- Class declaration
#include "BoxRBF.h"

#include "RBFSolver.h"

//--- Registration defines
#define BOXRBF3__CLASS		BOXRBF3__CLASSNAME
#define BOXRBF3__NAME		BOXRBF3__CLASSSTR
#define	BOXRBF3__LOCATION	"OpenMobu"
#define BOXRBF3__LABEL		"RBF Vector"
#define	BOXRBF3__DESC		"RBF Vector Interpolator"

#define BOXRBF4__CLASS		BOXRBF4__CLASSNAME
#define BOXRBF4__NAME		BOXRBF4__CLASSSTR
#define	BOXRBF4__LOCATION	"OpenMobu"
#define BOXRBF4__LABEL		"RBF Quaternion"
#define	BOXRBF4__DESC		"RBF Quaternion Interpolator"

//--- implementation and registration
FBBoxImplementation(BOXRBF3__CLASS);		// Box class name
FBRegisterBox(	BOXRBF3__NAME,				// Unique name to register box.
				BOXRBF3__CLASS,				// Box class name
				BOXRBF3__LOCATION,			// Box location ('plugins')
				BOXRBF3__LABEL,				// Box label (name of box to display)
				BOXRBF3__DESC,			// Box long description.
									FB_DEFAULT_SDK_ICON		);	// Icon filename (default=Open Reality icon)

FBBoxImplementation(BOXRBF4__CLASS);		// Box class name
FBRegisterBox(	BOXRBF4__NAME,				// Unique name to register box.
				BOXRBF4__CLASS,				// Box class name
				BOXRBF4__LOCATION,			// Box location ('plugins')
				BOXRBF4__LABEL,				// Box label (name of box to display)
				BOXRBF4__DESC,			// Box long description.
				FB_DEFAULT_SDK_ICON);	// Icon filename (default=Open Reality icon)


const char * FBPropertyBaseEnum<EFunctionType>::mStrings[] = {
	"Linear",
	"Gaussian",
	"Multiquadratic",
	"Inverse Multiquadratic",
	0 };

int BoxRBF3::ReadCountFromConfig() const
{
	FBConfigFile	lConfig("@OpenMoBu.txt");

	char buffer[64] = { 0 };
	sprintf_s(buffer, sizeof(char) * 64, "6");
	const char *cbuffer = buffer;
	bool lStatusAuto = lConfig.GetOrSet("Box RBF", "Number Of Connectors", cbuffer, "How many input targets box rbf will have");

	int count = 6;

	if (true == lStatusAuto)
	{
		count = atoi(cbuffer);
	}

	return count;
}

/************************************************
 *	Creation
 ************************************************/
bool BoxRBF3::FBCreate()
{
	// Properties

	FBPropertyPublish(this, FunctionType, "Function Type", nullptr, nullptr);
	FBPropertyPublish(this, Height, "Height", nullptr, nullptr);
	FBPropertyPublish(this, Sigma, "Sigma", nullptr, nullptr);
	FBPropertyPublish(this, Scale, "Data Scale", nullptr, nullptr);

	FBPropertyPublish(this, UseGlobalSigma, "Use Global Sigma", nullptr, nullptr);

	Height.SetMin(0.00001);
	Sigma.SetMin(0.00001);

	Height = 10.0;
	Sigma = 10.0;
	Scale = 100.0;
	UseGlobalSigma = true;

	m_NumberOfTargets = ReadCountFromConfig();

	m_NumberOfTargets = std::max(m_NumberOfTargets, MIN_NUMBER_OF_TARGETS);
	m_NumberOfTargets = std::min(m_NumberOfTargets, MAX_NUMBER_OF_TARGETS);

	m_Pose = nullptr;
	m_OutInterpolate = nullptr;
	for (int i = 0; i < MAX_NUMBER_OF_TARGETS; ++i)
	{
		m_Targets[i] = nullptr;
		m_OutScale[i] = nullptr;
		m_Radii[i] = nullptr;
	}

	// Input Node

	const int dim = GetPlugDim();

	m_Pose = AnimationNodeInCreate(0, "Pose", (dim == 3) ? ANIMATIONNODE_TYPE_VECTOR : ANIMATIONNODE_TYPE_VECTOR_4);

	char buffer[64];

	for (int i = 0; i < m_NumberOfTargets; ++i)
	{
		sprintf_s(buffer, sizeof(char)* 64, "Target %i", i);
		m_Targets[i] = AnimationNodeInCreate(i+2, buffer, (dim==3) ? ANIMATIONNODE_TYPE_VECTOR : ANIMATIONNODE_TYPE_VECTOR_4);
	}

	// local radii
	for (int i = 0; i < m_NumberOfTargets; ++i)
	{
		sprintf_s(buffer, sizeof(char)* 64, "Radius %i", i);
		m_Radii[i] = AnimationNodeInCreate(i+100, buffer, ANIMATIONNODE_TYPE_NUMBER);
	}

	// Output Nodes

	for (int i = 0; i < m_NumberOfTargets; ++i)
	{
		sprintf_s(buffer, sizeof(char)* 64, "OutScale %i", i);
		m_OutScale[i] = AnimationNodeOutCreate(i+200, buffer, ANIMATIONNODE_TYPE_NUMBER);
	}

    m_OutInterpolate = AnimationNodeOutCreate ( 1, "OutInterpolate", ANIMATIONNODE_TYPE_NUMBER );

	return true;
}

/************************************************
 *	Real-time engine evaluation
 ************************************************/
bool BoxRBF3::AnimationNodeNotify(FBAnimationNode* pAnimationNode, FBEvaluateInfo* pEvaluateInfo)
{
	// Read from properties

	double height, sigma, scale;

	const int ftype = FunctionType.AsInt();
	Height.GetData(&height, sizeof(double), pEvaluateInfo);
	Sigma.GetData(&sigma, sizeof(double), pEvaluateInfo);
	Scale.GetData(&scale, sizeof(double), pEvaluateInfo);

	constexpr double SIGMA_FACTOR{ 0.001 };

	height *= 0.001;
	sigma *= SIGMA_FACTOR;
	scale *= 0.01;

	const bool useGlobalSigma = UseGlobalSigma;

	// Read the data from the input node

	double pose[4]{ 0.0 };
	if (!m_Pose->ReadData(pose, pEvaluateInfo) || !PrepareInput(pose, scale))
	{
		return false;
	}

	// collect connected targets, slots keeps a connector index of each one

	double targets[MAX_NUMBER_OF_TARGETS][4]{};
	double radii[MAX_NUMBER_OF_TARGETS]{};
	int slots[MAX_NUMBER_OF_TARGETS]{};
	int count = 0;

	for (int i = 0; i < m_NumberOfTargets; ++i)
	{
		if (!m_Targets[i] || !m_Targets[i]->ReadData(targets[count], pEvaluateInfo)
			|| !PrepareInput(targets[count], scale))
		{
			continue;
		}

		// a target without a connected radius uses the global sigma
		radii[count] = sigma;

		double radius = 0.0;
		if (!useGlobalSigma && m_Radii[i] && m_Radii[i]->ReadData(&radius, pEvaluateInfo))
		{
			radii[count] = radius * SIGMA_FACTOR;
		}

		slots[count] = i;
		count += 1;
	}

	if (count == 0)
	{
		return false;
	}

	// kernels of the targets and of the pose

	RBFSolver::Matrix kernels(count, count);
	RBFSolver::Vector poseKernels(count);
	RBFSolver::Vector poseDistances(count);

	for (int i = 0; i < count; ++i)
	{
		for (int j = 0; j < count; ++j)
		{
			kernels(i, j) = RBF(CalcDistance(targets[i], targets[j]), height, radii[i], ftype);
		}

		poseDistances[i] = CalcDistance(pose, targets[i]);
		poseKernels[i] = RBF(poseDistances[i], height, radii[i], ftype);
	}

	RBFSolver::Vector weights;
	double sum = RBFSolver::Solve(kernels, poseKernels, poseDistances, weights);

	// Output

	for (int i = 0; i < count; ++i)
	{
		m_OutScale[slots[i]]->WriteData(&weights[i], pEvaluateInfo);
	}

	m_OutInterpolate->WriteData(&sum, pEvaluateInfo);
	AnimationNodesOutDisableIfNotWritten(pEvaluateInfo);
	return true;
}

bool BoxRBF3::PrepareInput(double* value, double scale) const
{
	for (int i = 0; i < 3; ++i)
	{
		value[i] *= scale;
	}
	return true;
}

double BoxRBF3::CalcDistance(const double* a, const double* b) const
{
	return (Eigen::Map<const Eigen::Vector3d>(a) - Eigen::Map<const Eigen::Vector3d>(b)).norm();
}

double BoxRBF3::RBF(double input, double height, double sigma, int ftype) const
{
	sigma = std::max(sigma, 1e-8);

	switch (ftype)
	{
	case EFunctionType::eLinear:
		return input * sigma;

	case EFunctionType::eGaussian:
		return std::exp(-(input * input) / (sigma * sigma));

	case EFunctionType::eMultiquadratic:
		return height * std::sqrt(input * input + sigma * sigma);

	case EFunctionType::eInverseMultiquadratic:
		return height / std::sqrt(input * input + sigma * sigma);

	default:
		return 0;
	}
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////
// Quaternion implementation (Vector4)

bool BoxRBF4::PrepareInput(double* value, double /*scale*/) const
{
	// NOTE: Data Scale is not used, a distance between rotations is already in 0..1 range
	Eigen::Map<Eigen::Vector4d> quat(value);

	const double length = quat.norm();
	if (!(length > 1e-8))
	{
		return false; // not a rotation
	}

	quat /= length;
	return true;
}

double BoxRBF4::CalcDistance(const double* a, const double* b) const
{
	// an angle between rotations, 180 degrees is 1.0. The same rotation could be stored as q or -q
	constexpr double PI{ 3.14159265358979323846 };

	// NOTE: both FBQuaternion and Eigen keep the components as x, y, z, w
	const Eigen::Map<const Eigen::Quaterniond> qa(a);
	const Eigen::Map<const Eigen::Quaterniond> qb(b);
	return qa.angularDistance(qb) / PI;
}
