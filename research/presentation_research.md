# Research digest — hackathon presentation PDF for Ruined City

## Source-backed requirements and judging facts

1. Starfield Labs' Ultimate AI Game Hackathon asks entrants to "build a game with AI" and use AI across engineering, systems and content. The event considers the whole game: idea, how it plays, how it looks/sounds, how AI is used, and how it is built. Its scoring categories are Gameplay, Use of AI, Technical execution, and Architecture/code. Source: https://starfieldlabs.ai/ai-hackathons/ultimate-ai-game-hackathon
2. The event submission form asks for a PDF presentation up to 50 MB that shows the game, how it plays, how AI was used, and how it is built. Source: user-provided submission-page text plus https://starfieldlabs.ai/ai-hackathons/ultimate-ai-game-hackathon
3. Starfield's general hackathon rules say slides are a PDF deck up to 50 MB when requested; incomplete submissions may be scored lower or excluded. They also stress clear presentation and accurate disclosure of every tool, model and API used. Source: https://starfieldlabs.ai/hackathon-rules
4. Game-pitch guidance recommends a title page with a strong visual, a brief player-experience description, setting, mechanics, gameplay footage, visual evidence, and a summary. Its central presentation advice is "show, don't tell" and avoid big chunks of text. Source: https://tkdev.dss.cloud/gamedesign/toolkit/game-design-presentation/
5. ReportLab's pdfgen canvas is a suitable low-level PDF generation API; pages are painted explicitly, `showPage()` ends a page, and `save()` writes the PDF. TrueType fonts can be embedded with `TTFont` + `pdfmetrics.registerFont`, and Unicode text is supported. Sources: https://docs.reportlab.com/reportlab/userguide/ch2_graphics/ and https://docs.reportlab.com/reportlab/userguide/ch3_fonts/

## Deck strategy derived from the research

- Make a visual, 16:9, dark tactical deck rather than a text report.
- Map the deck directly to the four scoring categories: gameplay, use of AI, technical execution, architecture/code.
- Use real in-game captures for claims about the playable build. Use AI concept sheets only when labeled as art-direction/concept references.
- Keep every slide concise: one strong headline, at most 3-5 short evidence bullets/callouts, large visuals/diagrams.
- Include exact engineering metrics and pipeline proof because the hackathon explicitly scores architecture/code and use of AI.
- Do not claim disabled or unfinished features as playable. In particular, the companion-squad classes exist, but `RCSpawnDirector.cpp` currently logs "solo mode; companion squad disabled", so the core presentation must present the current build as a solo survivor game. Do not market active companion gameplay.
