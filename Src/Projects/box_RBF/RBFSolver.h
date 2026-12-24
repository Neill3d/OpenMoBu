#ifndef __RBF_SOLVER_H__
#define __RBF_SOLVER_H__

/**	\file	RBFSolver.h
*	Weights of RBF targets, shared by the vector and the quaternion boxes.
*
*	Sergei Solokhin (Neill3d) 2026
*/

#include "BoxRBF.h"

#include <algorithm>
#include <cmath>

// Eigen
#include <Eigen/Dense>

namespace RBFSolver
{
	// fixed maximum size, there is no memory allocation during the evaluation
	using Matrix = Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, Eigen::ColMajor, MAX_NUMBER_OF_TARGETS, MAX_NUMBER_OF_TARGETS>;
	using Vector = Eigen::Matrix<double, Eigen::Dynamic, 1, Eigen::ColMajor, MAX_NUMBER_OF_TARGETS, 1>;

	//! The closest target gets the whole weight, equally distant ones share it.
	inline void NearestWeights(const Vector& distances, Vector& weights)
	{
		const double limit = distances.minCoeff() * (1.0 + 1e-6) + 1e-9;

		weights = (distances.array() <= limit).cast<double>().matrix();
		weights /= weights.sum();
	}

	/** Compute target weights for a pose. A pose equal to a target gives 1 for that target and 0 for the others.
	*	\param	kernels			(i, j) is a kernel of the target i at the target j.
	*	\param	poseKernels		kernel of each target at the pose.
	*	\param	poseDistances	distance from the pose to each target.
	*	\param	weights			result, the sum of weights is 1. A weight could be outside of 0..1 between and beyond the targets.
	*	\return	sum of the weights before the normalization, it shows how well the targets cover the pose.
	*/
	inline double Solve(const Matrix& kernels, const Vector& poseKernels, const Vector& poseDistances, Vector& weights)
	{
		// NOTE: the minimum norm solution shares the weight between targets with the same pose
		const Eigen::CompleteOrthogonalDecomposition<Matrix> decomposition(kernels);
		weights = decomposition.solve(poseKernels);

		const double sum = weights.sum();
		const double absSum = weights.cwiseAbs().sum();

		// too far for a narrow kernel (all are zero), a single target with a linear kernel, or weights cancel each other.
		//  Normalized weights of a fading gaussian tend to the closest target, so there is no jump
		if (!std::isfinite(absSum) || absSum < 1e-200 || sum < 1e-3 * absSum)
		{
			NearestWeights(poseDistances, weights);
			return (std::isfinite(sum)) ? std::max(sum, 0.0) : 0.0;
		}

		weights /= sum;
		return sum;
	}
}

#endif /* __RBF_SOLVER_H__ */
