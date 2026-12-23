// SPDX-FileCopyrightText: 2025-2026 Kevin Griffing
// SPDX-License-Identifier: AGPL-3.0-only

// What the ACE Music dice roll. Most are adapted from the 200 example prompts in the
// ACE-Music-V1-Flash repository (Apache License 2.0; see THIRD_PARTY_NOTICES.md), which are
// written the way the model's training captions were: they describe what a listener hears.
// Tempos, keys and lengths are left out, since the tab sets those, and so are artist names.

#pragma once
#include <JuceHeader.h>
#include <iterator>

namespace ace_music_prompts
{
inline constexpr const char* instrumental[] = {
    // Ours.
    "Late-night jazz trio instrumental with brushed snare, walking upright bass and warm piano voicings. An easy swing groove runs from the first bar, intimate and close-mic'd.",
    "Motorik indie rock instrumental with clean interlocking guitars, melodic bass and dry live drums. A brighter guitar harmony joins in the second section over the same steady pulse.",
    "Dusty boom bap instrumental with a syncopated kick, crisp snare and chopped electric piano. The bass sits deep in the pocket, with vinyl crackle and plenty of space.",
    "French house instrumental with filtered funk guitar, rubbery bass and a steady four-on-the-floor kick. The filter opens into a bright, euphoric chorus.",
    "Dub reggae instrumental with a deep melodic bass line, offbeat organ and rimshot. Short tape echoes trail off into the room around the beat.",
    "Dream pop instrumental with chorus guitar, soft drum machine and hazy analog pads. A countermelody drifts in as the arrangement opens up.",
    "Broken-beat soul instrumental with Rhodes, syncopated live drums and warm electric bass. Rich chords turn over a loose, head-nodding groove.",
    "Minimal synthwave instrumental with an arpeggiated bass, gated snare and a clear lead motif. A second synth layer builds over the same pulse.",
    "Chamber folk instrumental with fingerpicked acoustic guitar, pizzicato cello and hand percussion. Warm, woody and steady, with a gentle forward drive.",
    "Cinematic downtempo instrumental with felt piano, low strings and a sparse kick. A simple repeated motif grows into wide chord voicings.",
    "Afrobeat instrumental with interlocking clean guitars, live percussion, melodic bass and short horn answers. The groove leads, hypnotic and bright.",
    "Liquid drum and bass instrumental with soft electric piano, rounded sub bass and a tight rolling breakbeat. Smooth, late-night and wide.",

    // Adapted from the ACE Music examples.
    "Gentle modern Anatolian electro-folk instrumental. A plucky synthesized baglama leads with dry, crisp transients, answered by soft drum machine patterns emulating a darbuka. Relaxed, intimate and close-mic'd, with microtonal ornaments and delicate tactile sound design.",
    "Funk pop instrumental with a catchy alto sax hook, Brazilian funk beat, synths, light cavaquinho and round bass. Immediate, repeating hook, a short solo and a polished modern mix.",
    "An emotional yet epic orchestral fusion instrumental blending Chinese-inspired motifs with cinematic elements. Metallic percussion and electric guitars pulse alongside plucked strings and bamboo flutes, evolving into an intense section with layered brass and electronic arpeggios. Melancholic yet hopeful.",
    "Anthemic pop-rock instrumental, bright electric guitars over steady drums, warm piano doubling the hook. Starts tender with clean guitar and sparse piano, then blooms into a wide, open chorus with big tom fills and a soaring lead guitar melody.",
    "Playful psychedelic rock instrumental duet. A sharply fingerpicked acoustic guitar plays a syncopated, skipping melody while an electric guitar enters with crisp reverse delay and luminous slapback echoes, weaving counter-melodies. Interlocking riffs multiply into a swirling, kaleidoscopic texture.",
    "Lilting, swaying 1970s easy listening instrumental with folk, americana and psychedelic pop-rock colors. Intertwining melodies, bouncing syncopated drums, strings and electric piano, expansive and anthemic.",
    "An upbeat and polished instrumental blending bossa nova rhythms with smooth jazz. Warm acoustic bass plays melodic walking lines under a crisp samba-like groove on the ride cymbal. Clean electric guitar trades nimble leads with bright, jazzy piano chords. Breezy, feel-good lounge vibe.",
    "A slow power ballad instrumental with bold, resonant drumming and a steady, driving beat. Verses build with emotive piano and lush pads, the chorus surges with thick electric guitars, and the bridge spotlights a soaring electric guitar solo.",
    "Country rock instrumental with a driving groove, twangy Telecaster and crying pedal steel trading lively call and response. Sharp drum accents, bass walk-ups and small turnaround fills. Intimate dry mix, crisp and upfront.",
    "Hybrid reggae, electro and grunge instrumental. Laid-back offbeat guitar over deep sub bass, shimmering synth leads and sidechained pads, with crunchy overdriven rhythm guitar adding a gritty edge. Atmospheric delays and plate reverbs, smooth melodic piano woven through.",
    "Jazz afro-fusion instrumental with a laid-back swung groove, warm Rhodes chords carrying the melody, and a clean electric guitar loop that answers each phrase. A breakdown strips to guitar, Rhodes and hand percussion. Intimate, nostalgic and punchy-mellow mix.",
    "East Asian contemporary folk instrumental with a buoyant pulse and call-and-response phrases. Bright Chinese pipa carries a dancing lead while lightly strummed acoustic guitar answers, then a middle section softens into sparse plucks. Crisp fingerpicks, resonant strings, clean airy mix.",
    "New age and contemporary jazz instrumental with a flashy melodic acoustic guitar lead, Native American flute accents and a strong groovy bassline. Crisp percussion, atmospheric pads, ethereal and cinematic, 1990s feel.",
    "Ambient fantasy RPG soundtrack blending retro chiptune, adventure game scoring and world folk at a gentle swung pulse. Mallets, guzheng and celesta open, then shakuhachi calls and restrained orchestral percussion widen the scene. Nostalgic, cozy and steady.",
    "Modern cinematic fusion instrumental. Arabic percussion, oud and frame drum meet Western orchestral strings and modern ambient synths. Emotional crescendos, inspiring, powerful and hopeful.",
    "1980s city pop instrumental with synth pop, funk and jazz fusion. Lush synth layers, soulful sax solos, tight rhythm section, guitar solos and sweeping string arrangements, vibrant and groovy.",
    "Instrumental neo-soul and jazz fusion with a feel-good bounce. A big melodic saxophone theme returns often, over syncopated ghost notes, snappy rim clicks, funky bassline, Rhodes stabs and subtle clav accents. Polished radio-ready mix.",
    "Relaxed chillwave and indie pop instrumental. A clean, melodic electric guitar with light delay plays arpeggiated chords over shimmering synth pads, then a four-on-the-floor drum machine and groovy bassline enter. A funky breakdown brings in a slightly distorted synth bass riff.",
    "A bright, uplifting instrumental duet. A resonant grand piano plays hopeful, cascading melodies over a steady acoustic guitar strum that feels like a heartbeat. Clear, warm and harmonious.",
    "Fast, brassy variety-show marching band instrumental. A big opening fanfare leads into a driving snare-line groove with busy xylophone runs, cartoony slide whistles and tuba bass. Short punchy phrases, sudden stops, and call and response between trumpets and woodwinds.",
    "An emotional cinematic instrumental that begins with a gentle, arpeggiated piano melody over lush, reverb-drenched synth pads, builds gradually, then erupts into an anthemic post-rock soundscape with powerful electronic drums and soaring lead synths.",
    "Honky-tonk country instrumental with a two-step feel and playful pedal steel lead. Light acoustic guitar and brushed snare, then bass pulses and porch-party strums, with a final lift from handclaps and ride shimmer. Spacious, warm, bright and inviting mix.",
    "Fast-paced 1990s hard rock instrumental. Twin overdriven guitars locked in tight syncopated harmonies, relentless double-kick drums, barking bass and Hammond organ stabs, opening into a wild, over-the-top organ solo. Occasional half-time hits for drama.",
    "Tribal electronic dance instrumental where acoustic hand drums and world percussion lead over a techno beat. Epic, floating synths and orchestral touches give it lift, always with the drums up front.",
    "Acoustic blues and jangle pop instrumental. Strummed acoustic and chorused electric guitars craft a catchy motif over crisp drums and melodic bass, with arpeggiated keys and tambourine adding layers toward an energetic final crescendo.",
    "Psychedelic soul instrumental, playful and joyful, with a solo electric guitar through a vintage wah pedal. Sharply rhythmic staccato funk vamps alternate with swirling chord turns. Crisp dry space, bright plucks and tiny pause-and-snap transitions.",
    "A Cambodian pop ballad instrumental with chorused clean guitar arpeggios, melodic bass and steady acoustic drums, interlaced with intricate Khmer percussion. Lush 1990s pop layers, with a synth lead imitating traditional winds in the bridge.",
    "Neoclassical metal instrumental with a fat-toned, lightning-fast lead guitar and occasional staccato. Uplifting intro, 80s drums, deep bass, a gradual build and a catchy, memorable melody.",
    "Anatolian rock instrumental with an unhurried sway and an earthy percussion pulse. Sparse saz phrases and open room decay alternate with quiet winding melodies before a brief fuller lift. Hand drum taps, rough edges and a dusty open-air mix.",
    "Darkwave instrumental with industrial pop, gothic rock and techno. Pulsing rhythm, deep bass, precise electronic percussion, dark guitars, immersive synths and atmospheric pads.",
    "Playful rocksteady instrumental. Bouncing upright bass and a sharp, rim-clicking snare leave wide spaces in the rhythm while a heavily delayed electric guitar stabs bright chords on the offbeats. Rough, organic live trio sound, like a lively street corner at night.",
    "An upbeat instrumental folk-pop track driven by a lively accordion playing prominent melodies and chordal stabs. Clean electric guitar, a solid bassline and punchy acoustic drums, with spirited accordion solos, expressive guitar licks and brief breakdowns.",
    "A cheerful, nostalgic instrumental driven by 80s digital synthesis. Bright synth brass stabs play catchy melodies over shimmering pads, with a punchy gated-snare drum machine and a synthesized pan flute carrying the solos, like a vintage video game soundtrack.",
    "Ambient space instrumental with a gentle meditative pulse and soft retro chiptune undertones. Airy pads, oud, guzheng, pan flute and warm Rhodes, then shimmering arps and a restrained bass drift. Spacious, glowing and hopeful.",
    "A lively twist instrumental with vibrant drums, walking upright bass and syncopated guitar. An epic saxophone lead bursts in with playful, soaring melodies, with brass stabs, crisp handclaps and upbeat piano filling out the joyful arrangement.",
    "A dynamic rock and jazz fusion instrumental with intricate electric guitar riffs, syncopated drum patterns and driving bass. Interplay between saxophone and guitar, soaring keys, brass accents and virtuosic solos, ending in an electrifying improvised outro."
};

// Each of these says who sings.
inline constexpr const char* vocal[] = {
    "Classic boot-scootin' barroom country: bright lead, shuffling drums and upright-style bass walking hard on the 2 and 4. Fiddle answers the vocal lines, steel guitar swells in the turnarounds. Male vocals, tight stacked harmonies on the hook. Energy builds from toe-tap to full-on line-dance hoedown by the final chorus.",
    "Texas blues shuffle and electric blues rock with 1980s production. Expressive overdriven lead guitar, soulful male vocals with a drawl, honky-tonk upright piano, Hammond organ licks, tight driving drums and a walking bassline. Gritty and raw.",
    "1980s yacht rock with strong rhythmic piano driving the song, confident male lead vocal, tight drums, clean electric guitar rhythm and big stacked harmonies. Energetic and uplifting, polished analog production, arena-ready chorus.",
    "An anthemic 80s synth-rock track driven by bright, arpeggiated synthesizer melodies and lush pads over a gated-reverb drum machine beat. Powerful, impassioned male tenor vocal, clean electric guitar chords and a wailing, distorted guitar solo. The chorus is big and soaring with layered backing vocals.",
    "Progressive metal anthem with groovy heavy riffs, creative guitar solos and intricate melodies in a non-linear structure, topped with crystal clear male vocals.",
    "Epic 80s-inspired power ballad with male vocals over lush darkwave pads, melodic synth leads and a warm, weighty low end. Soft verse with spacious drums, then a soaring half-time chorus with stacked harmonies and big reverb. A ripping guitar solo over the bridge before a final, anthemic chorus.",
    "Cinematic folk-pop, acoustic and emotional, uplifting and anthemic. Acoustic guitar, orchestral harp and subtle strings, with a warm male baritone and a rich, commanding female alto in harmony.",
    "Irish dance rock with male and female Irish vocals, hard-hitting drums and fast, virtuoso violin trading with synth.",
    "Melodic rap-rock and emo trap fusion with crunchy guitars and heavy deep bass. Male verses ride rhythmic rap flows over punchy drums, then bloom into soaring, soulful female hooks. The chorus layers both voices in a duet, balancing aggression and melody.",
    "1980 disco-pop with a festive, celebratory party vibe. Male lead voice and bright mixed backing vocals, clean disco drums, round simple bass line, bright brass section, clean funky guitar, Rhodes, pop synth and handclaps.",
    "Emotional ambient pop ballad that blooms into a bright, upbeat finale. Sparse piano and soft pads, breathy female vocals close to the mic, then warm bass, light percussion and airy synth bells as hope returns. The final chorus lifts with stacked harmonies and a subtle dance pulse.",
    "Bluegrass with bright mandolin and rolling banjo, male vocals. Fiddle carries a singable hook over hard-walking upright bass. Verses stay in a tight, stripped trio feel, then the chorus blooms with full-band strums, stacked harmonies and a driving train-beat snare. Warm, close-mic vocal, front-porch energy.",
    "Contemporary gospel with a slow build and warm atmosphere. Hammond organ, grand piano, live drums, strings, praise team harmonies and gospel runs behind an expressive lead vocal. Smooth, warm and dynamic.",
    "Upbeat country-blues with a strong shuffle groove. Rhythmic, slightly gritty and playful male vocal riding the groove with blues phrasing. Electric guitar, tight drums and forward momentum, with a catchy, light chorus. Modern blues swagger with a knowing smile.",
    "An ethereal Celtic new-age ballad with delicate harp arpeggios and a clear, gentle female lead vocal, lush string pads and soft shakers. The chorus swells with rich, layered harmonies, and an expressive violin takes an emotional solo over driving hand drums before the harp returns.",
    "Bright modern pop with a light dance pulse, male and female vocals trading leads. Clean palm-muted guitars, bouncy synths and tight sidechain bass in the verses, a big layered hook with group shouts in the chorus. The bridge lifts with airy pads and a tom build.",
    "80s vaporwave with synthesizers, drum machine and claps, and a solo female vocal that is bold, cocky and confident.",
    "A heartfelt singer-songwriter ballad built around warm acoustic guitar chords and an emotive cello melody. The male vocal is clear and earnest with a slight rasp. Soft drums and bass, nostalgic and bittersweet, building into fuller choruses before a quiet outro.",
    "1990s old-school hip hop and pop rap, an upbeat summer anthem. Funky slap bassline, joyful piano chords, bright brass section, boom-bap drums, rhythmic male rap vocals and melodic female backing vocals. Feel-good and nostalgic.",
    "City-pop ballad with emotional male vocals. Soft acoustic guitar and close-miked piano in the intro, then a surge of bright, heavy synth chords in the chorus. Intimate, spacious verses, stacked harmonies, and a melodic guitar solo that lifts into the final hook.",
    "Pop-punk and power pop anthem with crystal clear female vocals. Energetic and bright, full band, 2000s vibe, with an electric guitar solo.",
    "Cheerful pop-reggae for a beach party, with catchy singalong vocals. Funky ukulele, bouncy bass, light percussion, offbeat guitar chops, subtle conga and claps, with a warm, playful saxophone solo. Clean modern mix, big final chorus.",
    "Retrowave with indie rock and smooth jazz influences and a bright, gritty, slightly throaty female vocal. A steady 80s-inspired drum machine beat with soft jazz hi-hats, analog synth warmth and subtle guitar riffs. Proud, tender and quietly defiant.",
    "EDM track with urgent four-on-the-floor kicks, syncopated hi-hats and crisp claps. Alternating male and female vocals with vocoder layers and lush harmonies. Punchy pop punk guitars mesh with bright synths, and effects-heavy drops electrify each chorus.",
    "Warm acoustic pop ballad with a country touch and female vocals. Gentle fingerpicked guitar and soft piano under intimate verses, subtle pads blooming into a wide, emotional chorus. Light percussion and bass enter on the hook, with airy backing harmonies hugging the lead.",
    "Upbeat gospel choir with bright piano stabs, a clapping groove and call-and-response hooks. Male vocals lead with a playful sermon-style delivery, the choir stacks thick harmonies on the hook, and organ swells lift key phrases into a joyful, over-the-top final chorus.",
    "Hard rock anthem sung as a male and female duet, trading verses and joining in unison choruses with layered harmonies. Syncopated guitar riffs, powerful distorted guitars, explosive drum fills and dramatic breaks where only the vocal shouts remain.",
    "A pulsing disco-funk groove with syncopated congas, punchy bass and crisp guitar. Vibrant strings carry lush melodies while sharp horns engage in spirited call and response. Stacked, dynamic vocals weave harmonies over each chorus, vibrant and nostalgic.",
    "Modern R&B with a dance pulse and a night-city atmosphere. Smooth male falsetto vocals with expressive vibrato, tight kick, airy pads and shimmering synth. Emotional, romantic and slightly nostalgic, with clean reverb and sidechain compression.",
    "Country pop rock with driving acoustic guitar, dynamic electric leads and steady drums. The chorus highlights addictive, layered vocal harmonies, while tasteful pedal steel adds twang. Catchy transitions and an anthemic instrumental break.",
    "80s synthwave, modern electro rock and city pop with an emotional female vocal, energetic but bittersweet. Bright synth leads, gated reverb drums and a pulsing bassline, dreamy reverb, dynamic builds and drops.",
    "Energetic arena-style rock with a bold opening riff, strong rhythmic strum and powerful drums. Clean verses, a rising pre-chorus and a massive hooky chorus with thick guitars and crowd-style backing vocals. The bridge drops to a catchy whistle before the final chorus explodes.",
    "Retro 80s and trap blend with lush synth pads, bright arps and a sharp, springy snare groove. Male vocals are silky on the verses, more open and urgent in the hook. Sub bass hugs the kick, and the bridge strips to vocal, snaps and a single synth lead.",
    "Bright alternative rock that balances emotional depth with energetic forward motion. Guitars shift from clean rhythmic verses to powerful distorted choruses, while the male lead vocal gradually builds in intensity to expressive high notes.",
    "70s soul-funk groove with crisp rhythm guitar chops, round bass and tight live drums, a playful strut. Lightly raspy male vocals, stacked call-and-response hooks on the chorus, brass stabs on the turnarounds. The bridge strips down to bass, claps and gang vocals before an explosive final chorus.",
    "Slow-burn Latin rock ballad with electric guitars and soulful sax weaving call and response between vocal lines. Verses stay intimate over warm arpeggios and soft toms, the chorus lifts with wide chords, melodic bass and stacked male vocals.",
    "Goth rock with deep overdriven bass, tom-heavy drums and a dark, wide guitar wall. Verses stay tense and understated, then the chorus explodes with a powerful, tragic melody and stacked male vocals. Synth pads give a cold, cinematic halo around the voice.",
    "Dusty modern country with twangy Telecasters, steady train-beat drums and warm male vocals. Verses stay storytelling and intimate, the chorus widens with stacked harmonies and ringing slide guitar, with a brief half-time lift on the last hook for an anthemic singalong finish.",
    "Moroccan-Andalusian trap beat with Arabic percussion and hypnotic oud phrases. Male vocals with a laid-back melodic rap flow, a hook that blooms with stacked chants and airy reverb, and sub bass gliding under rolling darbuka patterns.",
    "Blues soul with expressive electric guitar lines and a steady rhythm section. Heavy guitar riffs lift the pre-chorus and chorus, fusing with lush pop synth layers. A clear female vocal soars above, supported by gospel-tinged backing harmonies.",
    "Melodic rock ballad with male vocals. Clean electric arpeggios in the verses, bass and toms building under a restrained, slightly hoarse lead. The chorus hits with crunchy rhythm guitars, wide drums and a soaring top line, with \"oh-oh\" backing vocals shadowing key phrases.",
    "Sunny contemporary folk with bright acoustic guitar and ukulele strumming, lively banjo picking and rhythmic hand percussion. Fiddle weaves melodic fills, and unison vocals and a warm lead radiate campfire joy, ending in a heartfelt, voices-only outro.",
    "Retrowave, punchy drums, crunchy guitars, expressive female vocal, background voices, brass orchestra, saxophone solo, electric guitar solo, staccato strings",
    "A bright disco groove with punchy acoustic guitar riffs and crisp, syncopated hand percussion. Lively melodic bass anchors rich 80s-inspired synth pads and brass stabs, and sparkling electric piano complements catchy string lines under energetic group vocals.",
    "Fingerpicked acoustic guitar intertwined with spacious synth pads, leading into crisp phonk-inspired drums and pulsing deep bass. Seductive female vocals glide above, building to a chorus of warped synths and catchy vocal chops.",
    "Modern AOR with gentle, breathy tenor vocals over lush synth pads and clean electric guitar arpeggios. A gated snare drives a dynamic lift into an anthemic chorus, with soaring belted vocals atop layered harmonies, shimmering guitars and warm synths, then a melodic guitar solo.",
    "A vibrant fusion of pop, R&B, orchestral hip hop and funky soul. Punchy 808s, syncopated claps, melodic electric guitars and funky basslines, with soaring string stabs and subtle brass bursts. Powerful female vocals blend bold melodic hooks with rhythmic confidence. Radiant and fearless.",
    "A tight, clean funk rhythm section merges with lush synths, gated drums and neon-bright leads, layered atop jazz fusion chord voicings. Male and female vocals intertwine dramatically in a sweeping 80s retrowave soundscape.",
    "80s synthwave with driving cinematic energy, iconic gated reverb drums, a pulsing analog bassline and shimmering poly-synths. Soaring, melancholic male vocals in a high-octane, neon-noir atmosphere.",
    "Future funk and nu-disco with a dominant slap bassline, heavy four-on-the-floor kick and groovy electric guitar riffs. Sparkling retro-futuristic synths, energetic male vocals with soulful belting, dynamic brass hits and glossy modern production.",
    "Chill lo-fi rap with a relaxed female vocal, clear spoken-word flow that turns slightly melodic in the chorus. Acoustic guitar, soft lo-fi drum machine, warm sub bass, atmospheric pads and occasional flute. Contemplative, peaceful and nostalgic.",
    "An emotional pop-rock power ballad opening with an expressive cello melody over delicate piano arpeggios. The arrangement builds into a dramatic duet between clear male and female lead vocals, with heavily distorted guitars, powerful drums drenched in reverb and a melodic guitar solo.",
    "An infectious pop beat blending electronic and dance elements, driven by punchy kick drums, crisp claps and synth bass. Verses feature smooth pads and shimmering arpeggios, building into a bold, anthemic chorus with layered vocal harmonies and dynamic synth leads.",
    "Epic symphonic metal ballad with male vocals. Tense, palm-muted guitars under the verses, legato violin carrying the main motif. The chorus explodes into double-kick, wide distorted guitars, soaring string lines and stacked harmonies. The bridge strips back to voice, clean guitar and solo violin.",
    "Bright pop-rock opening with a tape-warbled synth hit, then driving electric guitars, punchy live drums and deep bass. Upbeat, melodic male vocals with stacked harmonies, a catchy pre-chorus lift, and a hooky bridge with palm-muted guitar, claps and wide delay throws.",
    "An explosive glam metal anthem driven by heavily distorted, chugging rhythm guitars and flashy lead guitar with tapping arpeggios and whammy bar dive bombs. A powerful male vocalist delivers soaring, gritty high notes over punchy drums, with gang-style backing vocals in the chorus.",
    "Big party rock blending a four-on-the-floor house kick with overdriven guitars and bright synth stabs. Male vocals lead a rowdy singalong. Tight verses over chugging power chords, tom builds and clap layers, then a chorus of gang shouts and stacked harmonies."
};

// Never the prompt already in the field: a dice that repeats reads as one that did nothing.
inline juce::String pick(bool wantInstrumental, const juce::String& current, juce::Random& random)
{
    const auto* pool = wantInstrumental ? instrumental : vocal;
    const int count = wantInstrumental ? (int) std::size(instrumental) : (int) std::size(vocal);
    int choice = random.nextInt(count);
    if (current == pool[choice])
        choice = (choice + 1 + random.nextInt(count - 1)) % count;
    return pool[choice];
}
}  // namespace ace_music_prompts
