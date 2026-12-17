# Noted

Noted 1.1.0 is a Windows desktop sticky-note and notebook program written in C with the native
Win32 API. It is an independent project informed by the public feature
descriptions for [Zhorn Stickies](https://www.zhornsoftware.co.uk/stickies/);
it does not use Stickies code or assets.

Made by - Apofisy -. Built with AI: the code was written by Claude (Anthropic).
The same credit is in Help > About.

**[Download Noted 1.1.0](https://github.com/Apofisy/Noted/releases/latest)** (installer or portable, free)  ·  [Website](https://apofisy.github.io/Noted/)  ·  [Roadmap](ROADMAP.md)  ·  [Questions and ideas](https://github.com/Apofisy/Noted/discussions)

![Typing a list in Noted: a heading, numbered items with a lettered sub-list, and to-dos, all formatted as they are typed](docs/screenshots/lists-demo.gif)

## Screenshots

**The notebook:** branches, groups and pages on the left, the page on the right, with headings, numbered and lettered lists, to-dos, a table and a picture.

![Noted's main window with a page about a weekend trip](docs/screenshots/main-window.png)

**A sticky note on the desktop** (any page can pop out as one), and **the Drawing board**, here marking up a picture from a note:

<p>
  <img src="docs/screenshots/sticky-note.png" alt="A page popped out as a sticky note" width="40%">
  <img src="docs/screenshots/drawing-board.png" alt="The Drawing board editing a picture from a note" width="58%">
</p>

## Recent changes

**1.1.0: notes with more structure**

- **Sticky notes:** one click on the title bar shows the menu, and a double click opens the note full screen and back. Dragging the pencil scrollbar follows the mouse (it used to freeze until the mouse stopped), and the title bar no longer shows doubled minimize and pin symbols.
- **Clicking in a sticky note's text puts the cursor where you point** even while the note's menu is showing: the title bar slides to make room for the menu, so the text no longer jumps when the menu closes.
- **Scrolling reaches the end** of a note whose last line is a picture or big text.
- **Deleting the space above a floating picture or shape** brings it up with the text, instead of pushing it further down.
- **Numbered steps on notes.** *Draw → Numbered step* puts a round numbered marker (1, 2, 3 …) wherever you click on a page, in the colour you pick, as on the Drawing board. Drag a step to move it, drag its handle to make it bigger, and delete one to renumber the others.
- **Numbered and lettered lists.** *Format → Numbered* offers 1. 2. 3., 1) 2) 3), a. b. c., a) b) c), A. B. C., i. ii. iii. and I. II. III. (Ctrl+/ for 1. 2. 3.; they are also in the right-click menu under Paragraph). **Indent** and **Outdent** (Tab and Shift+Tab on a list item, or Alt+Shift+Right/Left) move an item a level: 1. → a. → i., and coming back out carries on the outer count (1. 2. *a. b.* 3.).
- **Lists start as you type, with the spacing done for you.** Type `1. `, `1) `, `a. `, `a) `, `A. `, `i. `, `- `, `* ` or `[] ` at the start of a line and it becomes that kind of list or a to-do. Every list and to-do keeps an even gap after its mark and a hanging indent, so a long item wraps under its own words, not under the number or box. Enter starts the next item (to-dos too); Enter on an empty item ends the list (in a sub-list, it goes back a level first), and Backspace at the start of an item takes its number off.
- Fixed: making a long, wrapped line a to-do put a box at the start of every screen line of it. It now gets one box.
- Fixed: *Normal text* and *Clear formatting* made text a little bigger (11 pt) than the text you type (9.75 pt, Windows' standard size). They now go back to the typing size, and pages brought in from OneNote use it too.
- **Headings.** *Format → Styles* gives Heading 1, 2 and 3, Normal text and Clear formatting (Ctrl+Alt+1, 2, 3, Ctrl+Alt+0, Ctrl+Space). They are also in the right-click menu under Paragraph.
- **Tables.** *Insert → Table* adds a table from 2×2 to 6×8, or any size up to 20×60. Tab moves between the cells. Right-click in a table (or *Insert → Table → This table*) to insert a row above or below, a column left or right, delete a row, a column or the table, or select it; the table keeps its width and its cells keep their formatting.
- **Tables from and to Excel.** *Insert → Table → From an Excel or CSV file…* brings in a sheet of an .xlsx workbook (you pick the sheet if there are several) or a .csv/.txt file, with the first row in bold; dates and numbers come in as Excel shows them. A table can be saved as an Excel file (.xlsx) or a CSV file, or copied to paste straight into Excel. (Old .xls files: save them as .xlsx in Excel first.)
- **One Search button for everything.** *Home → Search* now holds **Search all notes** (Ctrl+E or Ctrl+K), **Find in this note** (Ctrl+F) and **Replace in this note** (Ctrl+H, with Replace all); the separate *Find in note* button is gone. Find starts with the words already in the search box.
- **Print** (*File → Print*, Ctrl+P): prints the note, or saves it as a PDF with Microsoft Print to PDF, with its title at the top and 2 cm margins. Shapes and floating pictures are not printed yet.
- **Edit a note's pictures in the Drawing board.** Double-click a picture in a note (or right-click it → *Edit in the Drawing board*, or *Draw → Edit picture*) to draw on it, crop, turn, mirror or rub out parts of it with all the board's tools, then **Save to note** puts it back where it was. This works for pictures in the text and for floating ones, and see-through parts stay see-through.
- **Import from OneNote.** *File → Import → From OneNote* brings your notebooks in from OneNote for Windows (all of them, or the one you pick): each notebook becomes a branch, each section a group, each page a note, with sub-pages indented, the original dates, and the text, headings, bullet and numbered lists, to-dos, tables, links and pictures. Quick Notes come too. OneNote itself is not changed. Handwriting, drawings and attached files stay in OneNote (the page says where they were), and password-protected sections are skipped until you unlock them. Needs the OneNote desktop app (Microsoft 365 or Office); the Windows 10 "OneNote for Windows 10" app can't be read by other programs.
- Notes on the desktop have Print, Find, Replace and Table in their menus too.
- A note with no title now shows its first line in grey in the title box and on its window, as it already did in the list, instead of "Untitled note".
- If the Print window can't open (for example, if no printer is installed), Noted now says why instead of doing nothing.
- The keyboard shortcuts list (Help) shows the new keys.

**1.1.0: a new Drawing board**

The Drawing board was rebuilt from the ground up to work like a real paint program (Paint, with layers as in GIMP).

- **A ribbon laid out like Paint's.** *Clipboard* (Paste, with Paste from a file; Cut; Copy), *Image* (Select, Free-form select, Smart select; a Select menu with Select all, nothing, Invert, Delete, Soften the edge and Select the background; Crop; Resize; Rotate; Flip), *Tools* (Pencil, Highlighter, Fill with colour, Text, Eraser, Colour picker, Numbered steps), *Shapes* (line, arrow, rectangle, rounded rectangle, oval, triangle, diamond, star, speech bubble; Outline and Fill), *Size* (a slider from 1 to 100 pixels) and *Colours*.
- **Colour 1 and colour 2, as in Paint.** The left mouse button draws with colour 1 and the right button with colour 2; shapes are outlined in colour 1 and filled with colour 2. Click Colour 1 or Colour 2, then a colour of the palette (right-click a swatch for colour 2). **Edit colours** makes any colour; **X** swaps the two.
- **Shapes stay editable until you finish them.** After you draw a shape it keeps its handles: drag them to resize it, drag the shape to move it, change its colour, size, outline or fill. It becomes part of the picture when you click elsewhere, press Enter or pick another tool. Shift keeps lines at 45 degrees and boxes and ovals even.
- **A picked area works like Paint's selection.** Drag inside it to move it; it then has eight handles to resize it and a round handle to turn it, which clicks into place at 0, 90, 180 and 270 degrees (Shift: steps of 15). Ctrl+drag leaves a copy behind, the arrow keys nudge it, Delete removes it, and a click outside (or Enter or Esc) puts it down. Rotate and Flip act on the picked area, or on the whole picture when nothing is picked. Shift adds to a pick, Ctrl takes away, and drawing stays inside the picked area.
- **Pasted pictures keep their transparency** and arrive as a floating piece on their own layer, ready to move, resize and turn. A picture larger than the canvas makes the canvas larger. You can also drop a picture file on the board, or use Paste from a file.
- **New tools:** **Fill with colour** (fills the area of one colour, without a pale seam along anti-aliased edges), the **Colour picker**, **Crop** (to the picked area; a free-form pick is cut to its shape), **Resize** (25% to 200%, or trim the empty edges), and **canvas size handles** on the right and bottom edges of the canvas.
- **Better text.** Drag a box (or click) and type several lines; the box grows as you type and the text wraps. Choose any font and size, bold, italic, underline, and text on a box of colour 2. What you see while typing is exactly what goes into the picture.
- **Layers** with small pictures of each layer in the panel. Right-click a layer for Rename, Show, See-through (100%, 75%, 50%, 25%), New, Copy, Merge down, Clear and Delete. The eraser makes a layer see-through, and paints white on the background.
- **A status bar** shows where the mouse is, the size of the picked area and the size of the picture. **Ctrl+mouse wheel** zooms (in Paint's steps, up to 1600%), the wheel scrolls, Shift+wheel scrolls sideways, Space+drag or the middle button moves the view. The window can be resized and maximised.
- **Keys:** P pencil, H highlighter, E eraser, K fill, I colour picker, T text, L line, A arrow, R rectangle, O oval, N numbers, S select, F free-form select, W smart select, [ and ] size; Ctrl+Z / Ctrl+Y undo and redo (50 steps), Ctrl+A, Ctrl+D, Ctrl+Shift+I, Ctrl+X, Ctrl+C, Ctrl+V, Ctrl+Shift+X crop, Ctrl+0 / Ctrl+1 / Ctrl+plus / Ctrl+minus zoom, Ctrl+Enter inserts into the note.
- **Faster.** Drawing costs about 5 ms per mouse move including the repaint, and a full repaint about 6 ms (it was about 28 ms).
- **Closing the board with Cancel or Esc asks first** if you drew anything, so a drawing is not thrown away by mistake.
- **A new icon for Draw > Drawing board** (the artist with a palette).
- **Other fixes:** a shape with too few points in a damaged notes file no longer reads random memory when drawn; a few unsafe pointer uses found by static analysis were tidied up.

**1.0.1**

- **Fixed: a popped-out note kept its old line wrapping after being resized** until something forced it to repaint.
- **Fixed: a popped-out note showed a scrollbar for space that was not there.** The pencil looked as if there was more below, but the note could not scroll to it.

**1.0 and earlier**

- **Fixed: Noted could crash on exit, when deleting a note for good, or when restoring a backup.** A closing note released its memory while its text box still pointed at it. Found by running the program under a memory checker (AddressSanitizer); after the fix the same tests, and about 3000 random actions through every command that stays inside Noted, report no memory errors.
- **Safer with your notes.** A damaged or missing notes file is no longer saved over: Noted keeps a copy in a `Damaged` folder, offers the last good copy, and otherwise closes without changing anything. A notes or drawings file held by another program, or written by a newer Noted, is left alone too. Saving writes the whole file, checks it, and only then puts it in place. Restoring a backup checks it first and cannot lose it half way. The lock settings are kept beside the backups, so a lost `settings.ini` does not make locked notes unopenable. Locking a note with many floating pictures no longer deletes the ones that did not fit (the limit went from 32 to 512). The Portable edition warns when it is run from inside a zip file.
- **Fixed: large pictures could be silently not saved.** In the main window, a second large photo pasted into a note showed on screen but was never saved. A note can now hold up to about 60 MB (it was 16 MB), and a paste or picture that would not fit is refused with a message. Do not go back to an older Noted once a note has grown past 16 MB: older versions cannot read it.
- **Other fixes.** Text typed just before Windows shuts down is saved, and open locked notes are locked again. Importing a file with 500 notes already no longer writes into another note. A version history cut off by a power cut keeps working. A table copied from a web page is pasted as a table. The installer replaces the program only once the new one is completely written.
- **Links make themselves.** Pasting from a web page now keeps its links, and links copied from one note to another travel with the words. An address becomes a link with or without `http://` (`example.com` at the next space or Enter after typing it; `www.` and e-mail addresses as you type). Clicking a `www.` or e-mail address used to say it could not be opened. Typing right after a link is no longer underlined. Pointing at a link shows the hand cursor in the main window too, not only in popped-out notes.
- **The recovery code now has its own box.** It is shown in squares, four characters to a group, like the box you type it into, with **Copy**, **Email it to me** (opens your mail app with a draft; Noted sends nothing) and **Done**. The password and recovery boxes follow dark mode too.
- **Fixed: locking could crash a note that has a floating picture** (found while testing, in a build never released).
- **Cursors that show what a handle does.** On a floating picture or shape, the cursor over each handle is now the resize arrow for that direction (left-right on the sides, up-down on top and bottom, diagonals on the corners), a small circular arrow over the round rotate handle, and the four-arrow move cursor over the picture itself. While you drag, the cursor stays the one for what you are doing (resizing, turning or moving). The Drawing board does the same: the turning cursor over the Rotate tool's round handle (and while turning), the four arrows over the picked area with the Move tool, and a crosshair for the drawing and pick tools; the Edit picture window shows a crosshair over the picture.
- **Floating pictures repaint much faster.** A floating picture is scaled once, to the size it is shown at, and painting it again (at every scroll step, every move of the note) is a plain copy of that: for a 2400 by 1800 picture shown 316 wide, about 0.13 ms instead of about 32 ms. It looks the same (checked pixel by pixel). While you resize a picture it is still drawn directly, since its size changes at every step.
- **Fixed: a drawing or shape below the last line of a note could not be scrolled to.** How far a note scrolls is set by its text, so a floating drawing or shape that hung below the last line was out of reach. Noted now adds empty lines at the end, as many as needed to reach below the lowest shape, whenever a shape is moved, resized or added, when a note is opened, and when you scroll. They are ordinary empty lines (you can delete them; they come back only if a shape still hangs below the text).
- **Fixed: a drawing at the bottom of a note could not be seen.** A drawing or picture put in line with the text is now sized to fit the visible part of the note, width and height, so it can always be seen whole. The mouse wheel in a note now scrolls by pixels instead of whole lines (a line holding a tall picture is as high as the picture, so line scrolling jumped past it), and it stops at the end of the text.
- **Fixed: selecting text from its end back to its start.** With live spelling on, every repaint of the note editor selected each misspelt word for a moment to read its font and then put the selection back as a plain start-to-end range. That broke a selection being dragged backwards (it collapsed to one character, or lost its anchor); dragging forwards was not affected. The font is now only read when nothing is selected.
- **Smarter Smart select (the magic wand).** Click a colour as before, or **click and drag** to set how similar colours must be, live (the percentage shows), like GIMP's fuzzy select. Colours are compared the way the eye does, the clicked colour is the average of the pixels around the click, the border is soft instead of jagged, and tiny holes and specks of noise are cleaned up. **Options...** (second row) adds: Connected only, **Ignore shading** (a lit and a shaded part of one colour count as alike), **Keep to edges** (the pick does not leak across a sharp edge), Smooth edges, and Average the clicked colour. The Edit picture window uses the same engine. 95 automated checks cover it.
- **Turning pictures by hand, like resizing.** A selected floating picture has a **round handle** on a stem above it (inside it, when it sits at the top of the note): drag it round and the picture turns about its middle, live; hold Shift for steps of 15 degrees. In the Drawing board the new **Rotate** tool does the same for the picked area, or for the whole picture when nothing is picked. The fixed-angle **Turn...** menu is gone. The pick tools now use the keys of GIMP: **Shift adds, Ctrl takes away, Shift+Ctrl keeps only the overlap** (Alt no longer does anything).
- **Finishing touches on the pixel tools.** The arrow keys nudge the picked area by a pixel (Shift: ten) in the Drawing board; the Edit picture window got **Lasso** and **Feather** too; blending the picked area back no longer leaves coloured specks at soft edges.
- **Lasso, Feather and Move in the Drawing board.** **Lasso** (the loop icon) picks the inside of an outline you draw by hand; **Move** (the hand icon) drags the picked area somewhere else, leaving the picture behind it; **Feather** (options row) softens the edge of the picked area by 2 to 40 pixels, so mirroring, moving or making it see-through fades out instead of cutting. Shift or Ctrl adds to the pick and Alt takes away, with every pick tool. Mirror area also respects a soft edge. A quarter turn no longer adds a stray row of see-through pixels. The pixel tools now have automated tests (85 checks in all).
- **Selection tools in the Drawing board, like an image editor.** Two new tools at the end of the top toolbar: **Select an area** (drag a box) and **Smart select** (click a colour and the area of similar colour is picked). Shift or Ctrl adds to the pick, Alt takes away. A second row under the toolbar has the controls: how similar colours must be (- / +), connected-only or the whole picture, Background (picks the paper or the picture's backdrop), Invert, None, **Mirror area** (left-right, top-bottom), mirror the **whole picture**, **Turn...** (5, 15, 30, 45, 90, 180 degrees either way; Picture tools gives any angle) and **See-through** (makes the picked area transparent). Undo takes these back too. The paper's edge no longer has half see-through pixels.
- **Drawing board zoom.** The drawing board now zooms from 10% to 800%: the - / + buttons and the percentage in the footer (click it to fit the whole picture or go back to 100%), the mouse wheel (it zooms where the pointer is, and keeps that spot under the pointer), Ctrl and plus, minus or 0. Shift+wheel moves sideways, Alt+wheel up and down, and Space+drag or the middle mouse button move the canvas. **Picture tools...** in the footer sends the drawing (with its picture) through the picture editor - any angle, mirror, smart select by colour, see-through areas - and brings it back.
- **Edit picture** is now a large button next to Floating picture on the Draw tab (select a floating picture first); it is also in the right-click menu of a floating picture.
- **Edit picture** (Draw > Edit picture, or right-click a floating picture): turn it by **any angle** (not just a quarter turn), mirror the whole picture or just an **area** (left-right or top-bottom), pick an area by rectangle or by **smart select** (click a colour and the area of similar colour is picked, with a tolerance slider, connected-area or whole-picture, Shift to add, Ctrl to take away, and a Pick the background button), make the picked area see-through, undo. The result is saved as a new picture file; the original is kept until nothing uses it.
- **Check backups** tab in Noted password help: looks inside every backup and says whether any still holds a readable copy of a locked note. It only looks; the Portable edition is found and checked too.
- **Stronger lock.** New passwords and recovery codes are made with 1,000,000 PBKDF2-SHA256 rounds (the old fixed 200,000 was below today's advice of about 600,000). The count is stored next to each password, so accounts made before keep working unchanged; change the password once (Review > Password) to move an old account to the stronger setting (this also makes a new recovery code). Windows' built-in crypto has no Argon2id, so PBKDF2 with a high count is used rather than a homemade algorithm.
- **No readable copy of a locked note in the backups.** Locking a note now goes through the Backups folder too: in each backup (and its shapes file) that note is replaced by its encrypted form, so restoring a backup still brings it back, behind the password. Notes locked by older builds get the same treatment the first time the password is entered after starting Noted. Backups from before locking existed in the file format (version 4 and older) cannot be rewritten and are left alone. Version history already skipped locked notes.
- **Review > Recovery code** makes a recovery code for the password you already have, without changing it (it asks for the password first). Use it once if your password was set before recovery codes existed. A new code replaces the old one, which then stops working.
- **Password boxes have the classic eye** beside each field to show what you typed (each field separately; Tab goes straight from one field to the next). **Forgot password?** asks for the recovery code in 24 squares, in groups of 4 with dashes like the code itself: typing moves to the next square, Backspace goes back, and pasting the whole code (any case, with or without dashes or spaces) fills them all. After a password is set, Noted offers to open your email app with the code in a draft to send to yourself; nothing is sent by Noted, and the default answer is No.
- **A forgotten Noted password can now be recovered - if a recovery code was saved for it.** Every time the password is set or changed (Review > Password), Noted also makes a one-time recovery code, shows it once and copies it to the clipboard. Save it somewhere other than Noted. If the password is later forgotten, Review > **Forgot password?** takes the code in its place and lets a new password be set; locked notes open normally under it afterwards. A password set (or last changed) by an older build has no code and cannot be recovered this way - there is no way around that, by design: the whole point of locking is that the text cannot be read without proving the password or the code, and nothing else is kept that could substitute for either. Changing the password always makes a fresh code, since an old one would otherwise point at a key nothing is sealed under any more.
- Shapes: **Fill** (a see-through tint inside a box, triangle or circle), **Line style** (solid, dashed, dotted), **Rotate** (a quarter turn, pictures included) and **Fit to note** (brings a shape or picture inside the note's width, smaller if needed) are in Draw > Arrange. **Shift+click** adds shapes to the selection, or drag a frame round them with the Select tool, so you can move, restyle, copy, rotate or delete several together. **Ctrl+A** then any Arrange button acts on every shape, including ones pushed past the right edge by narrowing the note: Fit to note brings them back. Shapes can no longer be dragged past the right edge of the note.
- **Version history** now keeps the shapes and floating pictures with each version, and going back to a version brings them back (versions saved by older builds have none, and keep your current shapes). Floating-picture files that no note, backup or version uses any more are removed at start (never younger than two days).
- **Locked notes hide their shapes and pictures.** The shapes and floating pictures of a locked note are not shown on the lock screen, and they are saved inside the note's encrypted text (the picture files too: locking takes them out of the pictures folder, unlocking puts them back, so no readable copy stays on disk while the note is locked; up to 32 pictures per note). A note locked by an older build keeps its shapes hidden but still in shapes.txt, and its picture files stay in the pictures folder, until you unlock it once; from then on it is saved the new way and locks like any other.
- **Right-click on a picture** (a floating picture or shape, or a picture in the line of text) now opens a menu for the picture itself: wrap (square, tight, top and bottom, behind, in front), fill, line style, rotate, fit to the note, make floating, copy, cut, delete. Right-click on text still opens the note's menu.
- A ribbon tab wider than the window (Draw on a small window) scrolls sideways with the mouse wheel over the buttons; the Arrange buttons are smaller so more fit.
- Fixed: an emoji (or anything else) put into a popped-out note could vanish a fraction of a second later, when the manager's older copy of the note was written back over it. The popped-out window is now treated as the newest copy.
- Fixed: the red spell-check squiggles and purple divider no longer paint over the "Links to..." label under the note in the manager.
- Ribbon: every command now lives in one place (To-do, Bullets, Highlight in Format; Time stamp, Pin, Rename, Delete in Home; Tags in Organize; New note only as Add page). The Draw tab has no Text label. In View, the two panels are called **Branches** and **Groups**, and the theme button says **Light mode** (with a sun) while the dark theme is on.
- Hovering a to-do box shows a check-mark cursor.
- Shapes and pictures have 8 handles: the corners resize and keep the proportions, the sides move only that side.
- The drawing board has a **Place** button in its footer (next to Insert into note): in line, in line centred, or floating in front of the text, behind it, with the text around it, or above and below. The choice is remembered. A floating drawing can afterwards be changed with Draw > Wrap text / Behind text / In front, and moved or resized with its 8 handles.
- Reminders: the note comes to the front and shakes, and a Windows notification appears. This is on by default and can be turned off in Settings > Desktop notes.
- Help > Shortcuts lists every shortcut.

## Safety and undo for shapes

- **Backups** (daily and "Back up now") now keep the shapes too, in a `.shp` file beside each `notes-....dat`; **Restore** brings them back with the notes (older backups have no `.shp`: the current shapes stay). Floating pictures live in the `pictures` folder next to `notes.dat` and are not removed by a restore.
- **Ctrl+Z / Ctrl+Y** undo and redo shape changes (draw, move, resize, delete, style, wrap, paste) when a shape change was the last thing you did; otherwise they act on the text as before.
- **Shapes follow the text**: each shape is tied to the line it sits next to and moves up or down with it when you add or remove text above.
- **Export** to .rtf/.txt and **Email draft** warn when a note has shapes or floating pictures, because those files cannot hold them.
- Fixed: Emoji in a popped-out note's menu bar did nothing; rolling a popped-out note up and putting it down again could leave it blank.

## Draw tab

Shapes are drawn straight on the note, like the shapes in a word processor. They are outlines by default, so the text stays readable; **Fill** adds a light see-through tint if you want it.

- **Smart pen** draws freely; when you let go, a stroke that looks like a line, an arrow, a box, a triangle or a circle is recognised and straightened into that shape. Anything else stays as a smoothed free stroke.
- **Line, Arrow, Box, Triangle, Circle**: drag on the note. An arrow goes from where you start to where you end, and has its head at the end.
- **Select**: click a shape to select it, drag it to move it, drag a handle to resize it, press Delete to remove it. Esc leaves shape mode (or clicking the active tool again).
- **Behind text / In front**: puts the selected shape behind the text (the text stays on top of the line) or in front of it.
- **Floating picture** puts a picture on the note that is not part of the text (unlike Insert > Picture, which sits in the line like a big character). It can be moved and resized with the Select tool, and **Behind text / In front** place it under or over the words. Noted keeps its own copy of the file in a `pictures` folder next to `notes.dat`.
- **Wrap text** (Draw > Arrange) works for the selected shape or picture, like Word: **Square** (the text flows around it), **Top and bottom** (the text stays above and below it), **Behind text** and **In front of text**. Square and Top and bottom move the text itself by giving the paragraphs next to the shape an indent or some space before them; this is undone when the shape moves, is deleted or gets another wrapping, and the text re-wraps a moment after you type. **Tight** makes the text follow the outline: a circle, triangle, line or free stroke, and for a picture the parts that are not see-through. Each paragraph keeps clear of the outline in its own rows, in a few steps (it works on whole paragraphs, not on single lines, so one long paragraph is as close as the widest part beside it). **Make floating** (Draw > Arrange) turns the inline picture you clicked in the text (an inserted picture, a drawing or an emoji) into a floating one, in the same place and size, with the text above and below it.
- **Shape style**: colour and thickness for new shapes; the selected shape changes too.
- Shapes belong to the note and keep their place on the page while the text above them changes (they do not move with the words). They are saved in `shapes.txt` next to `notes.dat`, and show in the manager and in the popped-out note.
- **Drawing board** opens a small drawing window for pictures: pen, line, arrow, box, circle, marker, text, **eraser**, **numbered steps**, **cover-up box**, undo, **redo** (Ctrl+Y) and clear. What you draw goes into the note as a picture. **Marker** highlights the selected text; **Mark up picture** does the same board on a picture you copied, for example a screenshot.

## Installing while Noted is open

If Noted is running when you install (or uninstall) it, the installer asks to close it. Noted is told to save everything and exit; it is only forced to close, after asking again, if it does not answer. After an install it opens again when you press Finish.

## Product direction

Keep the useful desktop-note behavior, but put related actions in a small,
predictable menu:

| Menu | What belongs there |
| --- | --- |
| **File** | Create, save, import/export, close to storage, restore, exit |
| **Edit** | Undo/redo, clipboard, text formatting, links, images, checklists |
| **Note** | Color/theme, font, size, opacity, alarm, lock, topmost, delete |
| **View** | Roll up, desktop notes, hidden/stored/closed notes, search, bulk actions |
| **Send** | Send/receive notes with explicit destination and consent |
| **Tools** | Tags, backups, startup/storage preferences, shortcuts, automation |
| **Help** | Searchable help, keyboard shortcuts, about |

The manager window is the reliable place to search, filter, recover, and act on
notes in batches. Note-specific actions stay on the note itself. Its documented
right-click menu keeps note management actions close to the note list, while
less frequent settings belong under **Tools** and note appearance belongs with
the note it affects.

## Feature coverage

### In this prototype

- Multiple independent, resizable desktop notes
- Editable note names shown consistently in each note title bar and in a
  searchable manager list
- Manager search across note titles and creation/last-modified dates; open a
  note with a double-click or Enter
- A quick double-click on a note opens it; a slower second click on its title
  renames it
- Click the **Title**, **Created**, or **Modified** column header to toggle
  ascending/descending order
- Right-click the manager list to create a note, or right-click a note for
  rename, delete, copy, and paste actions. Pasting appends the copied content
  with its rich formatting and images, while
  **Ctrl+Shift+V** appends plain text
- Text editing, Undo (**Ctrl+Z**), Redo (**Ctrl+Y**), and standard clipboard
  commands
- Save and restore note text, position, size, color, visibility, roll-up, and
  always-on-top state between runs
- Debounced automatic saving and an explicit **Save now** command
- Preset note colors plus a custom hue-and-shade picker
- Preset note, writing, and highlight colour menus display colour swatches
  instead of colour names; **None**, **Automatic**, and **Custom...** remain
  labelled options
- A OneNote-style **ribbon** across the top of the manager, with colour emoji
  buttons grouped by task (hover any button for a tooltip):
  - **File**: new, save, import, export, email draft, back up, restore,
    backup folder, start with Windows, global hotkeys, exit
  - **Home**: new/rename/pin/delete, **Add update**, time stamp, to-do,
    highlight, bullets, clipboard, search and tags
  - **Format**: font, bigger/smaller, size, bold, italic, underline,
    strikethrough, text colour, highlight, align left/center/right, bullets,
    to-do, change case. Bold, alignment and bullets light up to match the
    text at the cursor.
  - **Insert**: link, note link, picture, **emoji**, file path (a folder icon, drawn from our own picture), **divider** (a purple line that runs across the whole width of the note and follows it when the window is resized; it works in the manager and in sticky notes, and the old dotted dividers turn into it too), date & time, to-do, **code**. **Code** opens a small code window: pick a language (C, C++, C#, Java, JavaScript, TypeScript, Python, GDScript, Lua, Rust, Go, SQL, HTML/XML, CSS, JSON, Shell, PowerShell, or plain text), type or paste the code and see it coloured as you type (keywords, types, strings, comments, numbers, function calls, tags, $variables). Ctrl+Enter or Insert puts it into the note as a monospace block on its own lines, with a light or dark background to suit the note and no spell-check underlines. Selected text opens in the window to be coloured, and the window remembers the last language. It is also "Code..." in the right-click menu and the sticky note's Edit menu, and the Code button above the page. **Emoji** opens a small colour picker with 40 classic emoji (smileys, hands, heart, star, fire, warning, pin, rocket...). Click one and it goes into the note as a small picture at the cursor. "More emoji (Win + .)" opens the Windows emoji panel for text emoji. The same picker is "Emoji..." in the right-click menu of any note (manager or sticky) and in the sticky note's Edit menu.
  - **Draw**: pen, arrow, circle, box, line, marker and text open a drawing
    board (choice of 8 colours and 3 thicknesses, Undo, Shift for straight
    lines and even shapes). **Insert into note** puts the drawing in the note
    as a picture. **Mark up picture** opens the picture on the clipboard (for
    example a Windows+Shift+S screenshot) so you can draw arrows and circles
    on it.
  - **Organize**: tags, pin, colour, show/hide on the desktop, always on top,
    rename, delete
  - **Remind**: in 10 minutes, in 1 hour, tomorrow 09:00, pick a time, daily or
    weekly repeat, clear
  - **Review**: **Spelling** (F7) walks through each mistake with Change,
    Change all, Ignore, Ignore all and Add to dictionary; **Language** picks
    any spelling language installed in Windows; **Check as you type**
    underlines mistakes in red in the notebook page (right-click one for
    suggestions); **Word count**. Protect: **Lock**, **Unlock**, **Lock now**
    and **Password** (see Locked notes below).
  - **View**: notebook or list layout, show/hide all notes, dark mode
  - **Help**: keyboard shortcuts, about

  Organize, Remind, Tags, Delete and **Add update** act on *every* selected
  note (Ctrl+click or Shift+click in the list), so a batch of notes can be
  updated in one step. **Add update** appends one `[date time] text` line to
  each selected note. Toggles such as Pin, On top and Daily turn the setting
  on for all selected notes, or off when they all have it already. The tab
  strip shows how many notes are selected. Double-click a tab (or use the
  arrow on the right) to hide the ribbon; the mouse wheel over the tabs
  switches tabs.
- **OneNote-style notebook**: three columns, **Branch / Group > Page > Note**.
  - **Left - branches and groups.** A **BRANCH** is shown in capitals, bold,
    in a colour you pick; it holds groups (and notes). A **group** shows a small
    coloured ball and holds only notes; a group can also stand on its own, with
    no branch. Every note lives in a branch or a group (a note with no group
    goes to **General**). **TAGS** can be moved up and down but never deleted or put inside a
    branch (it is empty for now). The **Trash** always sits at the bottom of the
    list and cannot be moved.
    - **Add branch** and **Add group** on the Home tab (or right-click the
      tree). Right-click an entry for Add note, **Colour** (the name of a branch,
      the ball of a group), Move up / Move down, Rename and Delete (no note is
      deleted: they move to General, or to the branch). 
    - **Drag and drop** any entry up or down: drop on the top or bottom edge of
      a row to put it above or below, drop a group on the middle of a branch to
      put it inside, drop a group beside a top-level entry to take it out.
      Drag notes from the middle list onto any group or branch (or the Trash).
    - The order, colours and kinds are kept in `branches.txt`.
  - **Middle - the pages** (note titles) of the picked group or branch, in your
    order. **Add page** at the top adds one. Drag pages up or down (a purple line shows where one will land); in a branch the list shows its own pages, then each group's, and dropping next to another group's page moves the page into that group. A page can be a **sub-page** of
    the one above it, two levels deep: **Tab** / **Shift+Tab** indent and
    outdent, **Alt+Up** / **Alt+Down** move a page together with its sub-pages;
    the same are on the right-click menu, with **Add sub-page**.
  - **Right - the note**, with its **group** dropdown (to move it) and the
    tag box under the title.
  - **Old tags became `[[links]]`**: the first time this version starts, every
    tag a note had (other than `pinned`) is written at the end of that note as
    `[[tag]]` and taken off the tag box.  Notes saved with branches use file version 8, which older Noted builds
  cannot open.- **When a reminder goes off is always visible**: next to the open note's
  buttons ("Reminder: Tomorrow 09:00, every day"), in the note list, in the
  ribbon's tab strip for the selected note, in the desktop note's title bar,
  and as a confirmation in the status line right after setting it.
- **Locked notes**: Review > Lock protects the selected notes with one Noted
  password (made the first time you lock something). A locked note's text is
  stored encrypted (AES-256, key derived from the password with
  PBKDF2-SHA256), stays off the desktop and shows only its title until you
  Unlock. Locked notes lock again with Lock now, or when the manager is
  closed. Titles, tags, colours and reminder times are not encrypted. The
  password cannot be recovered: if it is forgotten, locked notes are lost.
  Backups taken before a note was locked still contain its readable text.
  Once a note is locked, the notes file is saved in a format older Noted
  builds refuse to open.
- Noted starts with its manager open and an icon in the Windows notification
  area; closing the manager leaves Noted running, left-click the icon to reopen
  it, or right-click for Open and Exit. Note windows can still appear normally.
  Start Noted with `--background` to keep the manager hidden at launch.
- **Notebook view** (the manager's default; View > Notebook view or List
  view): the left column has All notes, Recent, Pinned, Reminders, then your
  branches, groups and TAGS, and the Trash fixed at the bottom; the note list in the middle
  (in your own order, pins placed by Settings > Pinned notes) and the selected note's
  editor on the right with a title box and Pop out, Pin, Code, Copy and Tags
  buttons. A note is the same note in the manager and on the desktop: edits in
  either place appear in the other. New notes made in the manager stay in the
  manager until you pop them out. **Ctrl+K** or **Ctrl+F** jumps to the search
  box, which searches note text. Right-click the page for the full text-editing
  menu plus **Note settings** (colour, opacity, reminder, tags, pin, always on
  top, show on the desktop, export, email, delete); right-click a list row for
  the same settings. **Code** opens the code window (see Insert below).
  Tag a note `pinned` or use
  the Pin button to keep it at the top.
- Each note's title bar has a **minimize** button (sends the note to the
  taskbar; click its taskbar button to bring it back) and a **pin** button
  (always on top), both with tooltips
- A pencil-shaped scrollbar: slim at rest, full thickness on hover; drag the
  pencil, click the track to page, or use the mouse wheel. It appears only
  when the note has more text than fits.
- **Reminders** (Note > Reminder): in 10 minutes, in 1 hour, tomorrow 09:00 or a
  custom time, with daily or weekly repeat. When one is due the note comes
  forward and asks to snooze 10 minutes, snooze 1 hour or dismiss. Reminders
  missed while Noted was closed fire at the next start.
- **Checklists**: Edit > Checklist item (**Ctrl+L**) turns the selected lines
  into checkboxes; click a box to tick it and strike the line through
- **Note links** (Obsidian-style): type `[[` in a note or page and pick a note from the list; the text becomes `[[Note title]]` (blue when the note exists, amber when it does not). Click a link to open that note, or to create it if it is new; **Alt+Left** goes back. Select words and use Insert > **Note link** (or right-click > Link to a note) to link them. Under each page, **Linked from** lists the notes that link to it; renaming a note rewrites the links that point to it. Links are plain text, so search finds them too.
- **Trash**: deleting a note (Delete key, the ribbon, or right-click) moves it to **Trash** at the bottom of the left tree instead of destroying it. Trashed notes leave every list and the desktop, can still be read there, and are kept for 30 days. Right-click in Trash to **Restore**, **Delete for good** or **Empty Trash**; notes older than 30 days are removed at start-up. Locked notes and notes deleted from Trash are removed for good.
- **Version history**: Noted keeps earlier versions of each note in `%APPDATA%\Noted\History` (a version is saved a few minutes after a note changes, up to 30 per note). Home > **History**, Note > Version history or right-click > Note settings opens the list with a preview; **Go back to this version** restores it, after saving the current text as a version so the restore can be undone. Locked notes keep no history.
- **Find a word in any note**: **Ctrl+F** (or Ctrl+K) puts the cursor in the search box. Whatever you type is looked for in the text, title, tags and dates of **every** note in every branch (not just the branch picked on the left); results show their branch, the first one opens at once with the word highlighted in the page, and **Esc** clears the search, **Enter** jumps into the page and **Down** into the list. The trash is not searched.
- **Two different pins**: the **Pin** button (and "Pin in this list" in the right-click menu) holds a note in place in the list you are looking at (its group, its branch, or All notes / Recent / Reminders / Trash; each list keeps its own pins) and it cannot be dragged until unpinned; a small ðŸ“Œ shows in the list. **File > Settings > Pinned notes** chooses where pinned notes sit: newest on top and oldest at the bottom, always on top, always at the bottom, or custom (each stays at the row where it was pinned). The ðŸ“ button on a desktop note (and "Keep on top of other windows") only keeps that note above other windows and has nothing to do with the lists. Pinning from a desktop note's own menu pins it in all lists.
- **Reminder picker** (Remind tab > Pick a time..., or Daily / Weekly): a month calendar and a round clock - click the hour, then the minute (or drag the hand, or use the mouse wheel) - plus AM/PM and quick choices (in 10 minutes, in 1 hour, tomorrow, next Monday). Repeat: once, every day, every week on the days you tick (Mon-Sun), every month (keeps to the same day, even after a short month) or every year. A line at the bottom says exactly when the reminder will next go off. The picker lives in `src\reminder_picker.c` and `.h`.
- **Fold the columns**: **View > Sections** and **View > Pages** hide the left column and the page list; **Note only** (or **F11**) hides both so only the note is left, and brings them back. The choice is remembered.
- **Right-click a page** in the list: Add page / Add sub-page, Make sub-page (Tab), Make main page (Shift+Tab), Move up / down (Alt+Up / Down), Rename, Delete, **Cut note**, Copy note, Paste note, **Copy link to page** (puts `[[Title]]` on the clipboard) and Note settings. Cut copies the note's text and moves the note to the Trash, so nothing is lost.
- **Taskbar buttons for desktop notes**: popped-out notes normally have no taskbar
  button (so many notes never crowd the taskbar). **File > Settings > Desktop notes >
  Show every note on the desktop in the taskbar** gives each one a button
  (Windows groups them under the Noted icon); it takes effect straight away.
- **One copy at a time**: starting Noted again (from the shortcut, `Open Noted.cmd`
  or sign-in) does not open a second copy, which would overwrite the first one's
  notes; it brings the running copy's manager to the front. A portable copy and an
  installed one keep different notes, so they can run together. Minimizing the
  manager never takes the notes on the desktop with it.
- **Transparency** per note (View > Transparency on the notes manager's View tab, or View > Transparency in a desktop note's own menu; 0% is solid, up to 60%), **tags** (Note > Tags)
  and a **Dark** note colour with automatic light text
- The manager searches note text, titles, tags, dates and reminders, shows Tags
  and Reminder columns, and has bulk actions (select several notes, then
  right-click: show, hide, colour, tags, delete)
- **Tools** menu: back up now, restore from backup, open the backup folder,
  start with Windows, global hotkeys and dark mode. A backup of the notes file
  is taken automatically once a day and the latest 30 are kept in
  `%APPDATA%\Noted\Backups`. Settings live in `%APPDATA%\Noted\settings.ini`.
- **Global hotkeys** (Tools > Global hotkeys): **Ctrl+Alt+N** creates a note,
  **Ctrl+Alt+H** shows or hides all notes. A key combination another program
  already owns is left unregistered.
- File > **Import note** (.rtf or .txt), **Export note** (.rtf or .txt) and
  **Send as email draft** (opens your mail app with the note in a draft; nothing
  is sent until you send it). Notes are never sent anywhere automatically.
- The manager and note title bars follow the Windows dark-mode setting, or
  Tools > Dark mode. The manager uses themed (version 6) controls, Segoe UI,
  flat panels and a pill-style section list; each note's title bar takes on its
  own colour.
- The manager, note windows, and notification-area icon use `Noted_.png`
- Note menu bars hide when clicking in the editor and return when double-clicking
  the note's title bar
- A slower second click on a note's title bar starts renaming it; moving the
  title bar or clicking elsewhere cancels the pending rename
- Roll up is available in each note's **View** menu
- Rolled-up notes show only their title bar and note menu
- A confirmation step before permanently deleting a note
- A right-click editor menu for cut, copy, paste, select all, links, pictures,
  file paths, fonts, writing colour, size, style, case, highlighting, and
  paragraph alignment/bullets
- Right-click **Insert link** keeps selected text as the clickable label and
  asks for its destination; with no selection, it asks for both the label and
  destination. Custom links show an underline and hand cursor while hovered,
  and their destinations are saved with the note.
- Menu items have underlined access keys; press **Alt** and the underlined
  letter to open or activate them
- Highlight and writing-colour palettes with a **Custom...** hue-and-shade
  picker and live color preview
- Rich-text formatting and embedded PNG, JPEG, GIF, BMP, and TIFF pictures.
  Adding a picture takes no questions: **Insert > Picture** (the file dialog opens
  in your Pictures folder and remembers the last folder you used), **Ctrl+V** for a
  copied picture or screenshot, or **drag a picture file** onto the page. It appears
  at its own size, shrunk to fit the width of the page, keeping its proportions.
- File insertion as the selected file's full local path (the file itself is not
  copied into the note)

Notes are stored locally under `%APPDATA%\\Noted\\notes.dat` in rich-text
format, with note titles, timestamps, and link destinations. Existing
plain-text and rich-text note files are migrated when they are next saved. No
network service or account is required. Legacy notes without saved names or
timestamps appear as **Untitled note** with **Unknown** dates; editing or
renaming them records a modified date.

### Parity roadmap

The reference product describes more than basic desktop notes. To work toward
feature parity without crowding the menus, the next areas should be:

1. **Note content:** rich text and paragraph alignment, images, links,
   checklists, and formatted clipboard handling.
2. **Organization:** searchable management for desktop, hidden, stored, and
   closed notes; categories/tags; bulk actions; and selective backup recovery.
3. **Reminders:** one-time and recurring alarms with snooze, dismiss, and
   overdue states.
4. **Appearance:** fonts, saved styles/skins, opacity, resize controls, and
   accessible color choices.
5. **Desktop behavior:** global shortcuts, multi-monitor/DPI handling,
   roll-up, always-on-top, and configurable startup options.
6. **Sharing and integration:** sending and receiving notes, contacts,
   import/export, and a documented automation API.
7. **Preferences and recovery:** storage location, backup/restore, language
   support, and data migration.

These are roadmap items, not implemented features. They summarize feature
areas described by the reference product, not a claim that every optional
extension or third-party add-on is included. Network delivery and automation
should be designed with explicit consent and safe defaults.

Reference material: [main feature overview](https://www.zhornsoftware.co.uk/stickies/),
[release history](https://www.zhornsoftware.co.uk/stickies/versions.html),
[companion tools](https://www.zhornsoftware.co.uk/stickies/tools.html), and
[automation API](https://www.zhornsoftware.co.uk/stickies/api.html).

## Editions and folders

Noted comes as three programs, each one file (the sounds, the picture and the
icon are inside it):

| File | What it is |
|---|---|
| `dist\Noted-Portable.exe` | Portable: no install. Keeps your notes, settings and backups in a `Noted-Data` folder next to the .exe, so the folder can be copied or put on a USB stick. |
| `dist\Noted-Setup.exe` | Installer with its own dark design: a blue brand panel with the Noted icon, the name, "Made by - Apofisy -" and "Built with AI", then a welcome page (install location, desktop shortcut, start with Windows), a progress page and a "Noted is ready" page. For your Windows account (no administrator needed): installs to `%LOCALAPPDATA%\Programs\Noted`, adds Start menu (and optional desktop) shortcuts and an entry in Windows' installed apps (publisher: Apofisy), and uninstalls again (it asks before touching your notes). Your notes stay in `%APPDATA%\Noted`. |
| `dist\Noted.exe` | The normal program the installer installs. |

```
Noted\
  Open Noted.cmd       starts bin\Noted.exe
  bin\                 the program used day to day (Noted.exe)
  dist\                the three programs to hand out (built by scripts\build-release.ps1)
  src\                 all the source code (main.c, setup.c, noted.rc, ...)
  assets\              the picture (Noted_.png), the icon (noted.ico), the sounds, emoji\ (the 40 emoji pictures) and ribbon\ (ribbon icons that are pictures)
  CMakeLists.txt       the build description
  scripts\build-release.ps1    builds everything and fills dist\
  toolchain\           a portable compiler and CMake, for building without installing anything
  README.md            this file
```

**Updating the portable edition keeps your notes.** They are in the `Noted-Data` folder beside the program, not inside it. Close Noted (tray icon, **Exit Noted**), copy `Noted-Data` somewhere as a backup, then replace only `Noted-Portable.exe` in the same folder. If the new program is run from another folder it starts empty: move it next to `Noted-Data`, or move `Noted-Data` next to it.

## Build

Requirements: Windows 10 or later, CMake 3.20+, and a C/C++ compiler supported by
CMake (Visual Studio Build Tools or MinGW-w64). Run `scripts\build-release.ps1` to build the
three programs and copy them to `dist\`. The Visual Studio build uses
`src\gdiplus_c_shim.h` for the GDI+ flat API; the MinGW build uses its own header
and has not been tried since the pencil scrollbar and title-bar buttons were
added. A few parts are C++ because their Windows headers have no C
interface: `ribbon_draw.cpp` (Direct2D/DirectWrite, colour emoji),
`sketch.cpp` (GDI+ drawing board) and `spell_review.cpp` (Windows Spell
Checking API). `note_lock.c` encrypts locked notes with Windows CNG (bcrypt).

By hand:

```powershell
cmake -S . -B build
cmake --build build --config Release
```

The `build` folder only holds temporary build files; it can be deleted at any
time. Some antivirus programs remove `Noted-Setup.exe` right after it is built
(it writes to the registry and extracts a program, like any installer): allow the
`build` and `dist` folders if that happens.
## Prototype limitations

This is not a feature-complete replacement. Pictures are embedded (up to 32 MB
each); click a picture to get its frame and handles, and drag a handle to resize
it. Skins, network sharing and contacts are not
implemented. Noted is not DPI-aware, so on high-DPI screens Windows scales it
(correct size, slightly soft). The menu bars stay light in dark mode.

## Licence

Noted is free software under the **GNU General Public License v3.0** (see `LICENSE`, and `NOTICE.md` for the pictures and sounds). You may use, share and change it; if you share a changed version, you must share its source under the same licence. There is no warranty: back up your notes.

## Credits

- The logo, the 40 emoji and the ribbon icons were generated by the author with ComfyUI and the Z-Image Turbo model (Apache 2.0).
- The sounds were generated by the author with ComfyUI and Stable Audio 3 Medium (Stability AI Community License).
- The code was written with AI help (Claude, by Anthropic).

## If you forget the password

Double-click **Noted password help.vbs** (a small window, no console) (it sits next to Noted.exe, and in `dist\`). It finds your Noted data by itself (the installed one and any portable copy in the usual places), lets you pick between them, and has a Browse button for anywhere else. It has three tabs: (1) check a password you think it might be, trying Caps Lock and similar slips, (2) check that a saved recovery code is still the right one, and (3) start over: back up your files and set the password aside so you can choose a new one. Notes locked with the old password stay locked but are kept: they can be deleted like any note, and if you remember the old password (or its recovery code) later, Noted asks for it when you try to open them and they open again. Options 1 and 2 never change anything.

## Tests and signing

- **Automated tests:** `tests\tests.c` checks the password lock (passwords, recovery codes, encryption, tampering, old accounts) the shapes text format, the pixel tools, link finding, and the notes file (damaged, newer or very large files, finding a good copy, version history repair, lock settings copies). Run `cmake --build build --config Release --target NotedTests` then `ctest --test-dir build -C Release` (all passing). The window itself is still tested by hand.
- **Signing:** the programs are unsigned, so SmartScreen or antivirus may warn about them. `scripts\sign.ps1` signs everything in `dist\` once you have a code-signing certificate (a file, one installed in Windows, or `-SelfSigned` for a test one that only helps on your own PC). Only a certificate from a public authority removes the warning for other people.
