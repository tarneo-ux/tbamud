#4100
Magic User - 4100~
0 k 10
~
switch %actor.level%
  case 1
  case 2
  case 3
  break
  case 4
    dg_cast 'magic missile' %actor%
  break
  case 5
    dg_cast 'chill touch' %actor%
  break
  case 6
    dg_cast 'burning hands' %actor%
  break
  case 7
  case 8
    dg_cast 'shocking grasp' %actor%
  break
  case 9
  case 10
  case 11
    dg_cast 'lightning bolt' %actor%
  break
  case 12
    dg_cast 'color spray' %actor%
  break
  case 13
    dg_cast 'energy drain' %actor%
  break
  case 14
    dg_cast 'curse' %actor%
  break
  case 15
    dg_cast 'poison' %actor%
  break
  case 16
    if %actor.align% > 0
      dg_cast 'dispel good' %actor%
    else
      dg_cast 'dispel evil' %actor%
    end
 break
  case 17
  case 18
    dg_cast 'call lightning' %actor%
  break
  case 19
  case 20
  case 21
  case 22
    dg_cast 'harm' %actor%
  break
  default
    dg_cast 'fireball' %actor%
  break
done
~
#4101
Thief - 4103~
0 b 10
~
set actor %random.char%
if %actor%
  if %actor.is_pc% && %actor.gold%
    %send% %actor% You discover that %self.name% has %self.hisher% hands in your wallet.
    %echoaround% %actor% %self.name% tries to steal gold from %actor.name%.
    eval coins %actor.gold% * %random.10% / 100
    nop %actor.gold(-%coins%)%
    nop %self.gold(%coins%)%
  end
end
~
#4102
Mage's small talk~
0 b 3
~
switch %random.4%
  case 1
    say It isn't a who. I keep telling them. It isn't a who.
  break
  case 2
    emote measures a white thread on the wall, and writes it down, and swallows.
  break
  case 3
    say They only wanted to go home. Somebody ought to ring that bell.
  break
  case 4
    say The rope is gone. I looked. I'm no good at heights.
  break
done
~
#4103
Lamp seller's small talk~
0 b 3
~
switch %random.3%
  case 1
    say We never steal the lamps. They are just THERE. That is the bit I don't like.
  break
  case 2
    emote counts his coins again.
  break
  case 3
    say If I sit down in the gold room, you pull me out. Promise.
  break
done
~
#4104
Passage guard's small talk~
0 b 3
~
switch %random.3%
  case 1
    emote throws a dart. It hits the tax collector.
  break
  case 2
    say Harl only wanted to rest his feet.
  break
  case 3
    say Hear that? They have never once been late for work.
  break
done
~
$~
