"""Checks the Hollow Knight saves the unit tests wrote, with the independent reference in hk_ref.py."""
import os, sys
import hk_ref as hk

d = sys.argv[1]
def rd(name):
    return hk.read(open(os.path.join(d, name), 'rb').read())

orig, _ = hk.read(hk.make('enc'))
for kind in ('plain', 'bom', 'enc'):
    s, k = rd('hk_edited_%s.dat' % kind)
    assert k == kind, (kind, k)
    p = s['playerData']
    assert p['geo'] == 54321 and p['maxHealthBase'] == p['maxHealth'] == p['health'] == 7, p['geo']
    assert p['MPReserveMax'] == 66 and p['nailSmithUpgrades'] == 2 and p['nailDamage'] == 13
    assert p['hasShadowDash'] and p['hasDash'] and p['canDash'] and not p['canShadowDash']
    assert p['gotCharm_36'] and p['royalCharmState'] == 3 and not p['gotCharm_1'] and p['gotCharm_2']
    assert p['charmsOwned'] == 2
    # nothing else changed
    want = dict(orig['playerData'], geo=54321, maxHealthBase=7, maxHealth=7, health=7, MPReserveMax=66,
                nailSmithUpgrades=2, nailDamage=13, hasShadowDash=True, gotCharm_36=True, gotCharm_1=False,
                royalCharmState=3)
    assert p == want, [x for x in want if want[x] != p.get(x)]
    assert s['sceneData'] == orig['sceneData']

s, k = rd('hk_unlocked_enc.dat')
p = s['playerData']
assert k == 'enc'
assert p['geo'] == 999999 and p['maxHealthBase'] == 9 and p['MPReserveMax'] == 99 and p['charmSlots'] == 11
assert p['nailSmithUpgrades'] == 4 and p['nailDamage'] == 21
assert p['fireballLevel'] == p['quakeLevel'] == p['screamLevel'] == 2 and p['hasSpell']
for key in ('hasDash', 'canDash', 'hasShadowDash', 'hasWalljump', 'canWallJump', 'hasDoubleJump', 'hasSuperDash',
            'hasAcidArmour', 'hasDreamNail', 'dreamNailUpgraded', 'hasDreamGate', 'hasAllNailArts', 'hasCyclone',
            'hasDashSlash', 'hasUpwardSlash', 'hasNailArt', 'hasLantern', 'hasKingsBrand', 'hasTramPass'):
    assert p[key] is True, key
assert all(p['gotCharm_%d' % i] for i in range(1, 41)) and p['charmsOwned'] == 40
assert p['royalCharmState'] == 3 and p['grimmChildLevel'] == 1
assert p['dreamOrbs'] == 100 and p['rancidEggs'] == 2 and p['trinket1'] == 1   # not part of Max all
print('hk checks: ok')
