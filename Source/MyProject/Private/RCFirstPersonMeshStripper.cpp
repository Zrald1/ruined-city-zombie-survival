#include "RCFirstPersonMeshStripper.h"

#if WITH_EDITOR
#include "Engine/SkeletalMesh.h"
#include "Rendering/SkeletalMeshLODImporterData.h"
#include "SkeletalMeshTypes.h"
#endif

bool URCFirstPersonMeshStripper::StripMeshToFirstPersonArms(USkeletalMesh* SkeletalMesh, float UpperArmCutoffZCm, float MinArmWeight)
{
#if WITH_EDITOR
	if (!SkeletalMesh)
	{
		UE_LOG(LogTemp, Error, TEXT("RCFirstPersonMeshStripper: null skeletal mesh"));
		return false;
	}

	bool bStrippedAnyLOD = false;
	{
		FScopedSkeletalMeshPostEditChange ScopePostEditChange(SkeletalMesh);
		SkeletalMesh->InvalidateDeriveDataCacheGUID();
		SkeletalMesh->Modify();

		for (int32 LODIndex = 0; LODIndex < SkeletalMesh->GetLODNum(); ++LODIndex)
		{
			if (!SkeletalMesh->HasMeshDescription(LODIndex))
			{
				UE_LOG(LogTemp, Warning, TEXT("RCFirstPersonMeshStripper: LOD %d has no editable mesh description; skipping"), LODIndex);
				continue;
			}

			FSkeletalMeshImportData ImportedData;
			PRAGMA_DISABLE_DEPRECATION_WARNINGS
			SkeletalMesh->LoadLODImportedData(LODIndex, ImportedData);
			PRAGMA_ENABLE_DEPRECATION_WARNINGS

			const int32 PointCount = ImportedData.Points.Num();
			if (PointCount == 0 || ImportedData.Faces.Num() == 0)
			{
				continue;
			}

			TArray<float> UpperArmWeights;
			TArray<float> LowerArmWeights;
			TArray<float> HandWeights;
			UpperArmWeights.AddZeroed(PointCount);
			LowerArmWeights.AddZeroed(PointCount);
			HandWeights.AddZeroed(PointCount);

			for (const SkeletalMeshImportData::FRawBoneInfluence& Influence : ImportedData.Influences)
			{
				if (!ImportedData.RefBonesBinary.IsValidIndex(Influence.BoneIndex) || Influence.VertexIndex < 0 || Influence.VertexIndex >= PointCount)
				{
					continue;
				}

				const FString BoneName = ImportedData.RefBonesBinary[Influence.BoneIndex].Name.ToLower();
				if (BoneName.StartsWith(TEXT("upperarm")))
				{
					UpperArmWeights[Influence.VertexIndex] += Influence.Weight;
				}
				if (BoneName.StartsWith(TEXT("lowerarm")))
				{
					LowerArmWeights[Influence.VertexIndex] += Influence.Weight;
				}
				if (BoneName.StartsWith(TEXT("hand_")) || BoneName.StartsWith(TEXT("index_")) ||
					BoneName.StartsWith(TEXT("middle_")) || BoneName.StartsWith(TEXT("thumb_")) ||
					BoneName.StartsWith(TEXT("pinky_")) || BoneName.StartsWith(TEXT("ring_")))
				{
					HandWeights[Influence.VertexIndex] += Influence.Weight;
				}
			}

			float MaxAbsZ = 0.0f;
			for (const FVector3f& Point : ImportedData.Points)
			{
				MaxAbsZ = FMath::Max(MaxAbsZ, FMath::Abs(Point.Z));
			}
			// FBX import data is normally centimetres in UE. If a source was
			// authored in metres, interpret the cutoff in metres as well.
			const float CutoffZ = MaxAbsZ < 10.0f ? UpperArmCutoffZCm * 0.01f : UpperArmCutoffZCm;
			const float MinUpperArmWeight = 0.45f;

			TBitArray<> FaceToRemove;
			FaceToRemove.Init(false, ImportedData.Faces.Num());
			int32 RemovedFaceCount = 0;
			int32 KeptFaceCount = 0;

			for (int32 FaceIndex = 0; FaceIndex < ImportedData.Faces.Num(); ++FaceIndex)
			{
				const SkeletalMeshImportData::FTriangle& Face = ImportedData.Faces[FaceIndex];
				float MaxLowerOrHand = 0.0f;
				float MaxUpper = 0.0f;
				float CentroidZ = 0.0f;
				int32 ValidPoints = 0;

				for (int32 Corner = 0; Corner < 3; ++Corner)
				{
					const uint32 WedgeIndex = Face.WedgeIndex[Corner];
					if (!ImportedData.Wedges.IsValidIndex(WedgeIndex))
					{
						continue;
					}
					const int32 PointIndex = ImportedData.Wedges[WedgeIndex].VertexIndex;
					if (!ImportedData.Points.IsValidIndex(PointIndex))
					{
						continue;
					}

					MaxLowerOrHand = FMath::Max3(MaxLowerOrHand, LowerArmWeights[PointIndex], HandWeights[PointIndex]);
					MaxUpper = FMath::Max(MaxUpper, UpperArmWeights[PointIndex]);
					CentroidZ += ImportedData.Points[PointIndex].Z;
					++ValidPoints;
				}

				if (ValidPoints > 0)
				{
					CentroidZ /= ValidPoints;
				}

				const bool bKeepLowerOrHand = MaxLowerOrHand >= MinArmWeight;
				const bool bKeepLowerUpperArm = MaxUpper >= MinUpperArmWeight && CentroidZ <= CutoffZ;
				const bool bKeep = ValidPoints == 3 && (bKeepLowerOrHand || bKeepLowerUpperArm);
				if (bKeep)
				{
					++KeptFaceCount;
				}
				else
				{
					FaceToRemove[FaceIndex] = true;
					++RemovedFaceCount;
				}
			}

			if (RemovedFaceCount == 0)
			{
				UE_LOG(LogTemp, Warning, TEXT("RCFirstPersonMeshStripper: LOD %d selected no faces for removal"), LODIndex);
				continue;
			}
			if (KeptFaceCount == 0)
			{
				UE_LOG(LogTemp, Error, TEXT("RCFirstPersonMeshStripper: LOD %d selection would remove every face; refusing to save"), LODIndex);
				continue;
			}

			// Rebuild the source import data with only the kept faces. This is
			// the same compaction scheme as FLODUtilities::StripLODGeometry, but
			// the selection above uses skin weights and rest-pose position rather
			// than ambiguous UV space.
			FSkeletalMeshImportData StrippedImportedData = ImportedData;
			StrippedImportedData.Faces.Reset();
			StrippedImportedData.Wedges.Reset();
			StrippedImportedData.Points.Reset();
			StrippedImportedData.PointToRawMap.Reset();
			StrippedImportedData.Influences.Reset();

			TArray<int32> RemapVertexIndex;
			RemapVertexIndex.AddZeroed(PointCount);
			for (int32 VertexIndex = 0; VertexIndex < PointCount; ++VertexIndex)
			{
				RemapVertexIndex[VertexIndex] = INDEX_NONE;
			}

			StrippedImportedData.Faces.AddDefaulted(KeptFaceCount);
			StrippedImportedData.Wedges.AddDefaulted(KeptFaceCount * 3);
			int32 NewFaceIndex = 0;
			int32 NewWedgeIndex = 0;
			for (int32 FaceIndex = 0; FaceIndex < ImportedData.Faces.Num(); ++FaceIndex)
			{
				if (FaceToRemove[FaceIndex])
				{
					continue;
				}

				SkeletalMeshImportData::FTriangle& NewFace = StrippedImportedData.Faces[NewFaceIndex++];
				NewFace = ImportedData.Faces[FaceIndex];
				for (int32 FaceWedgeIndex = 0; FaceWedgeIndex < 3; ++FaceWedgeIndex)
				{
					SkeletalMeshImportData::FVertex& NewWedge = StrippedImportedData.Wedges[NewWedgeIndex];
					NewWedge = ImportedData.Wedges[NewFace.WedgeIndex[FaceWedgeIndex]];
					NewFace.WedgeIndex[FaceWedgeIndex] = static_cast<uint32>(NewWedgeIndex);
					const int32 VertexIndex = NewWedge.VertexIndex;
					if (RemapVertexIndex[VertexIndex] == INDEX_NONE)
					{
						StrippedImportedData.PointToRawMap.Add(ImportedData.PointToRawMap.IsValidIndex(VertexIndex) ? ImportedData.PointToRawMap[VertexIndex] : VertexIndex);
						NewWedge.VertexIndex = StrippedImportedData.Points.Add(ImportedData.Points[VertexIndex]);
						RemapVertexIndex[VertexIndex] = NewWedge.VertexIndex;
					}
					else
					{
						NewWedge.VertexIndex = RemapVertexIndex[VertexIndex];
					}
					++NewWedgeIndex;
				}
			}

			for (int32 InfluenceIndex = 0; InfluenceIndex < ImportedData.Influences.Num(); ++InfluenceIndex)
			{
				const int32 VertexIndex = ImportedData.Influences[InfluenceIndex].VertexIndex;
				if (!RemapVertexIndex.IsValidIndex(VertexIndex))
				{
					continue;
				}
				const int32 RemappedVertexIndex = RemapVertexIndex[VertexIndex];
				if (RemappedVertexIndex != INDEX_NONE)
				{
					SkeletalMeshImportData::FRawBoneInfluence& Influence = StrippedImportedData.Influences.Add_GetRef(ImportedData.Influences[InfluenceIndex]);
					Influence.VertexIndex = RemappedVertexIndex;
				}
			}

			PRAGMA_DISABLE_DEPRECATION_WARNINGS
			SkeletalMesh->SaveLODImportedData(LODIndex, StrippedImportedData);
			PRAGMA_ENABLE_DEPRECATION_WARNINGS

			UE_LOG(LogTemp, Display, TEXT("RCFirstPersonMeshStripper: LOD %d kept %d faces, removed %d faces"), LODIndex, KeptFaceCount, RemovedFaceCount);
			bStrippedAnyLOD = true;
		}
	}

	if (bStrippedAnyLOD)
	{
		SkeletalMesh->MarkPackageDirty();
	}
	return bStrippedAnyLOD;
#else
	UE_LOG(LogTemp, Warning, TEXT("RCFirstPersonMeshStripper is only available in editor builds"));
	return false;
#endif
}
