#15000
Thief - 15015~
0 b 10
~
set actor %random.char%
if %actor%
  if %actor.is_pc% && %actor.gold%
    %send% %actor% Ergan's right hand is in your purse, all by itself. He looks at it in horror.
    %echoaround% %actor% Ergan's right hand goes for %actor.name%'s purse, and he hits it with his left.
    eval coins %actor.gold% * %random.10% / 100
    nop %actor.gold(-%coins%)%
    nop %self.gold(%coins%)%
  end
end
~
#15001
Magic User - 15032~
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
#15002
Gwydion's small talk~
0 b 2
~
switch %random.3%
  case 1
    say He's played the four of hearts. ...He says that I shouldn't tell you that.
  break
  case 2
    emote looks at the ace of spades, and puts his boot on it.
  break
  case 3
    say That's four hundred and one.
  break
done
~
#15003
King Welmar's small talk~
0 b 3
~
switch %random.5%
  case 1
    say What was it like, in those places? No. Don't tell me yet. Have you eaten?
  break
  case 2
    say They'd left a gap on the label. They'd wanted to know what I can't bear to stop. I've been trying to think of one thing.
  break
  case 3
    emote rubs a small ivory mouse with his thumb.
  break
  case 4
    say Everybody tells me YES. They're crying when they say it. Have you noticed that?
  break
  case 5
    say It's on Friday. It always seems to be a few days off, doesn't it?
  break
done
~
#15004
Townsbridge ghost's small talk~
0 b 4
~
switch %random.3%
  case 1
    say SUPPER! It's getting COLD!
  break
  case 2
    emote goes to the door, and looks up the road, and down it.
  break
  case 3
    emote puts out five plates, and counts them.
  break
done
~
#15005
Castle guards' small talk~
0 b 1
~
switch %random.4%
  case 1
    say Are you coming on Friday? Can you DANCE?
  break
  case 2
    say He'll say yes. He's got to. Hasn't he?
  break
  case 3
    say That gray fellow had cold hands. I'd only taken his hat.
  break
  case 4
    emote stands up straight, and practices a turn.
  break
done
~
#15006
Training guards' small talk~
0 b 2
~
switch %random.2%
  case 1
    say Ow! Sorry. OW!
  break
  case 2
    say One, two, three. One, two... Which one's THREE?
  break
done
~
#15007
Jochem's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Welmar... bell, bar... tell, far... No.
  break
  case 2
    emote crosses something out, and chews his pencil.
  break
done
~
#15008
Captain Peter's small talk~
0 b 2
~
switch %random.3%
  case 1
    say Socks UP, Jochem.
  break
  case 2
    emote opens a small book at a blank page, and shuts it again.
  break
  case 3
    say We've got a plan for bees. Did they tell you about the bees?
  break
done
~
#15009
Training Master's small talk~
0 b 2
~
switch %random.2%
  case 1
    say And AGAIN! And smile! You're supposed to be ENJOYING it!
  break
  case 2
    say One, two, three. Now hit him.
  break
done
~
#15010
Royal Herald's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote opens a scroll, and gets as far as 'HE SAID', and folds it up again.
  break
  case 2
    say Mi, mi, mi. MI. Sorry. Did that hurt?
  break
done
~
#15011
Ergan's small talk~
0 b 2
~
switch %random.3%
  case 1
    say Peg. Tom Miller. Old Tom Miller. The baker's boy. Rose.
  break
  case 2
    say Two hundred and seventy-six. I'd wave to all of them, in the mornings.
  break
  case 3
    emote looks at his right hand, as if it were somebody else's dog.
  break
done
~
#15012
James's small talk~
0 b 2
~
switch %random.3%
  case 1
    say Will you be staying for the dancing? I'll put out a chair.
  break
  case 2
    emote straightens something that was straight.
  break
  case 3
    say I couldn't possibly comment.
  break
done
~
#15013
Cleaning woman's small talk~
0 b 1
~
switch %random.2%
  case 1
    say Lift up your feet, love.
  break
  case 2
    emote hums a waltz, and does a turn with the mop.
  break
done
~
#15014
Castle cockroach's small talk~
0 b 2
~
switch %random.1%
  case 1
    emote drags a crust into the hole, and comes back for the crumbs.
  break
done
~
#15015
Astrologer's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Two hundred and nine. Two hundred and ten. Two hundred and... Do you MIND?
  break
  case 2
    say A star should go out now and then. It's only manners.
  break
  case 3
    emote cuts a slice of very old cake, and sighs.
  break
done
~
#15016
King's lifeguards' small talk~
0 b 1
~
switch %random.2%
  case 1
    say I'm the other one.
  break
  case 2
    emote steps in front of the throne, and looks around, and steps back.
  break
done
~
#15017
Chef's small talk~
0 b 2
~
switch %random.2%
  case 1
    say Eleven thousand, six hundred and eight. EGGS. Don't touch that!
  break
  case 2
    say Who's been at the PIES?
  break
done
~
#15018
Cook's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote stirs one pot with a spoon, and stirs another one with a ladle, and gets them mixed up.
  break
  case 2
    say Two hundred and four. Two hundred and five. Is that one BITTEN?
  break
done
~
#15019
Treasury guards' small talk~
0 b 2
~
switch %random.2%
  case 1
    say What're YOU looking at?
  break
  case 2
    emote counts something on his feet, and stops when he sees you.
  break
done
~
#15020
Jerry and Michael's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote rolls the dice, and there's a groan from one side of the table.
  break
  case 2
    say Yes or no? I'll take buttons.
  break
done
~
#15021
Townsbridge dead's small talk~
0 b 1
~
switch %random.2%
  case 1
    emote stops in front of one of the boards, and puts a hand on it, and goes on.
  break
  case 2
    emote turns to the road, as if somebody had called.
  break
done
~
#15022
Pit fiend's small talk~
0 b 3
~
switch %random.3%
  case 1
    say TWO HUNDRED AND SEVENTY-SIX. IT WAS A PERFECTLY GOOD NUMBER.
  break
  case 2
    emote looks at something pale through the trees, and spits a coal.
  break
  case 3
    say WHO SAID THAT THEY COULD GET UP?
  break
done
~
$~
