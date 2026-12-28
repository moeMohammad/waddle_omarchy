# File format

What Waddle writes into PDFs and exports. A PDF annotated here must open correctly in any other PDF reader, and in the [Waddle apps for macOS, Windows and other Linux desktops](https://github.com/moeMohammad/waddle), which follow the same rules in their `docs/shared-spec.md`. Don't change the format here alone.

## Annotations

- Annotations are **standard PDF annotations**, written into the PDF. There are no sidecar files or private formats.
- The types Waddle creates are `Highlight`, `Underline`, `StrikeOut`, `Text` (sticky note), `FreeText` (text box) and `Ink` (pen).
- Text markup must include **QuadPoints**, or other readers won't show it.
- Text boxes use a standard PDF font (Helvetica) so they look the same everywhere.
- Line breaks in annotation text are stored as `\n`.
- Annotation geometry is stored in PDF page space, in points.
- Links, form widgets and popups are never erased, moved or deleted. Types such as squares, stamps and carets that other tools created can be edited.
- View state stays out of the file. Rotation, zoom and page position are reader state, kept in the app's settings. So are bookmarks, which belong to the file's path: Save As gives the new file a copy of them, in place of any that path had.
- Nothing changes on disk without an explicit save. Saving keeps encrypted files encrypted, and warns before a save that would invalidate a digital signature.
- If another program has changed the file since it was opened or last saved, saving asks before replacing that version.

When you change how an annotation is written, check that the file still opens correctly in another reader too, such as a browser. `mutool` shows a file the way MuPDF sees it. The test `annotateSaveReopen` covers the round trip.

## Markdown export

`src/tools/AnnotationExport.cpp` writes this format. It is the same, byte for byte, in every Waddle app.

```markdown
# Annotations: <document title>

## Page <printed page label>

- **Highlight:** "<quoted text>"
  - Note: <note text>
- **Note:** <note text>
- **Drawing**
```

- There is one section per page, in document order. The heading uses the printed page label.
- Quoted and note text have runs of whitespace collapsed to single spaces.
- Kind names are `Highlight`, `Underline`, `Strike-out`, `Note`, `Text box` and `Drawing`. `Squiggly` annotations are read too, and other types are called `Annotation`.
- An item with no text is just its bold kind name.

## Defaults

The default pen width is 2 pt and the default text size is 12 pt.

| Tool | Color |
|---|---|
| Highlight | `#FFEB3B` |
| Underline | `#2196F3` |
| Strike-out | `#E53935` |
| Note | `#FFD54F` |
| Pen | `#E53935` |
| Text | `#000000` |
