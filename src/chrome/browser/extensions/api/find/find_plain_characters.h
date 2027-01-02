// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_FIND_FIND_PLAIN_CHARACTERS_H_
#define CHROME_BROWSER_EXTENSIONS_API_FIND_FIND_PLAIN_CHARACTERS_H_

namespace extensions {

// The characters that find.find() takes for a plain one unless asked to match
// diacritics, and that aren't the plain one with an accent: each line has the
// plain one first. They are ICU's transliteration from Latin to ASCII
// (Latin_ASCII.txt), where it gives one character, as in Firefox
// (intl/unicharutil/util/base_chars.py).
inline constexpr char kFindPlainCharacters[] = R"chars(
DÐĐƉƊƋᴅᴆꝹＤⅅⅮ
OØᴏꝊꝌＯ
dðđƌȡɖɗᵭᶁᶑꝱꝺｄⅆⅾ
oøⱺꝋꝍｏℴ
HĦʜⱧꞪＨℋℍ
hħɦɧⱨｈℎ
iıɨᶖｉℹⅈⅰ
qĸʠꝗꝙｑ
LĿŁȽʟᴌⱠⱢꝆꝈＬℒⅬ
lŀłƚȴɫɬɭᶅⱡꝇꝉꝲｌℓⅼ
NŊƝɴꞐꞤＮℕ
nŋƞȵɲɳᵰᶇꝴꞑꞥｎ
TŦƬƮȾᴛꞆＴ
tŧƫƭȶʈᵵⱦꝷꞇｔ
sſȿʂᵴᶊẜẝꞩｓ
bƀƃɓᵬᶀｂ
BƁƂɃʙᴃＢℬ
CƇȻᴄꞒＣℂℭⅭ
cƈȼɕꞓｃⅽ
EƐɆᴇＥℰ
FƑꜰꝻＦℱ
fƒᵮᶂꝼｆ
GƓǤɢʛꞠＧ
IƖƗɪᵻＩℐℑⅠ
KƘᴋⱩꝀꝂꝄꞢＫ
kƙᶄⱪꝁꝃꝅꞣｋ
PƤᴘⱣꝐꝒꝔＰ℘ℙ
pƥᵱᵽᶈꝑꝓꝕｐ
VƲᴠỼꝞＶⅤ
YƳɎʏỾＹ
yƴɏỿｙ
ZƵȤᴢⱫⱿＺℤℨ
zƶȥɀʐʑᵶᶎⱬｚ
gǥɠɡᶃꞡｇℊ
jȷɉɟʝｊⅉ
AȺᴀＡ
UɄᴜᵾＵ
eɇɛᶒᶓⱸｅℯⅇ
JɈᴊＪ
RɌʀⱤꝶꞦＲℛℜℝ
rɍɼɽɾᵲᵳᶉꝵꞧｒ
mɱᵯᶆꝳｍⅿ
uʉᶙｕ
vʋᶌỽⱱⱴꝟｖⅴ
MᴍⱮＭℳⅯ
WᴡⱲＷ
xᶍｘℌⅹ
aᶏẚⱥａ
wⱳｗ
SⱾꜱꞨＳ
QꝖꝘＱℚ
XＸⅩ
0〇０
1１
2２
3３
4４
5５
6６
7７
8８
9９
'ʹʻʼʽˈ‘’‛′＇
"ʺ“”‟″〝〞＂
`ˋ｀
,‚、︐︑﹐﹑，､
<‹˂〈︿﹤＜
>›˃〉﹀﹥＞
-‐‑‒–—―︱︲﹘﹣－˗−
!¡︕﹗！
?¿︖﹖？
^˄ˆ＾
:ː︓﹕：
~˜～
.․。︒﹒．｡
/⁄／÷∕
[⁅〔〘〚︹﹇﹝［
]⁆〕〙〛︺﹈﹞］
*⁎﹡＊×
;︔﹔；
(︵﹙（
)︶﹚）
{︷﹛｛
}︸﹜｝
#﹟＃
&﹠＆
+﹢＋˖
=﹦＝
\﹨＼∖
$﹩＄
%﹪％
@﹫＠
_＿
|｜∣
)chars";

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_FIND_FIND_PLAIN_CHARACTERS_H_
