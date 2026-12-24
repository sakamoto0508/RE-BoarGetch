#include "Gadget/SwordAttackDataAsset.h"

const FSwordAttackSettings* USwordAttackDataAsset::Find(ESwordAttack Attack) const
{
	switch (Attack)
	{
	case ESwordAttack::Attack1: return &Attack1;
	case ESwordAttack::Attack2: return &Attack2;
	case ESwordAttack::Attack3: return &Attack3;
	case ESwordAttack::Dash: return &Dash;
	case ESwordAttack::Air: return &Air;
	default: return nullptr;
	}
}
