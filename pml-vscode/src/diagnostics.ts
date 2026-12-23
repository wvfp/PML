import * as path from 'path';
import * as vscode from 'vscode';
import { type RenderError } from './executor';

// ═══════════════════════════════════════════════════════════════════════════════
// Module-level collection reference
// ═══════════════════════════════════════════════════════════════════════════════

let _collection: vscode.DiagnosticCollection | undefined;

// ═══════════════════════════════════════════════════════════════════════════════
// initDiagnostics
// ═══════════════════════════════════════════════════════════════════════════════

/**
 * Initialises the PML diagnostics module with a VSCode diagnostic collection.
 *
 * Call this once during extension activation with the collection created by
 * `vscode.languages.createDiagnosticCollection('pml')`.
 */
export function initDiagnostics(collection: vscode.DiagnosticCollection): void {
  _collection = collection;
}

// ═══════════════════════════════════════════════════════════════════════════════
// setDiagnostics
// ═══════════════════════════════════════════════════════════════════════════════

/**
 * Sets inline diagnostics for a given URI from an array of PML render errors.
 *
 * Each leaf error is converted to one `vscode.Diagnostic`. Errors with a
 * non-empty `details` array are flattened so that every sub-error gets its own
 * squiggle. Ranges use the editor protocol's 1-based half-open positions
 * (`line`/`column` → `end_line`/`end_column`); errors without an end position
 * fall back to a zero-width range at the start position.
 *
 * @param uri    - The document URI to attach diagnostics to.
 * @param errors - The PML render errors to display.
 */
export function setDiagnostics(uri: vscode.Uri, errors: RenderError[]): void {
  if (!_collection) {
    return;
  }

  // Clear existing diagnostics for this URI first.
  _collection.delete(uri);

  const diagnostics: vscode.Diagnostic[] = [];
  for (const error of errors) {
    flattenDiagnostics(error, diagnostics);
  }

  _collection.set(uri, diagnostics);
}

// ═══════════════════════════════════════════════════════════════════════════════
// setDiagnosticsFromErrors (multi-file aware)
// ═══════════════════════════════════════════════════════════════════════════════

/**
 * Routes structured render errors to the document they belong to.
 *
 * Errors whose `filename` refers to an imported file are attached to that
 * file's URI; relative filenames are resolved against @p primaryUri's
 * directory. Errors without a usable filename (or with `<stdin>`) attach to
 * @p primaryUri.
 *
 * @returns Map of lowercase URI string → URI that received diagnostics. Callers
 *          should clear these URIs on the next successful render.
 */
export function setDiagnosticsFromErrors(
  primaryUri: vscode.Uri,
  errors: RenderError[],
): Map<string, vscode.Uri> {
  const touched = new Map<string, vscode.Uri>();
  if (!_collection) {
    return touched;
  }

  const leaves: RenderError[] = [];
  for (const error of errors) {
    collectLeafErrors(error, leaves);
  }

  const groups = new Map<string, { uri: vscode.Uri; diagnostic: vscode.Diagnostic[] }>();
  for (const leaf of leaves) {
    const uri = resolveDiagnosticUri(primaryUri, leaf.filename);
    const key = uri.toString().toLowerCase();
    let group = groups.get(key);
    if (!group) {
      group = { uri, diagnostic: [] };
      groups.set(key, group);
    }
    group.diagnostic.push(buildDiagnostic(leaf));
  }

  for (const [key, group] of groups) {
    _collection.set(group.uri, group.diagnostic);
    touched.set(key, group.uri);
  }

  return touched;
}

// ═══════════════════════════════════════════════════════════════════════════════
// clearDiagnostics
// ═══════════════════════════════════════════════════════════════════════════════

/**
 * Clears all PML diagnostics for the given URI.
 */
export function clearDiagnostics(uri: vscode.Uri): void {
  if (!_collection) {
    return;
  }
  _collection.delete(uri);
}

// ═══════════════════════════════════════════════════════════════════════════════
// Internal helpers
// ═══════════════════════════════════════════════════════════════════════════════

/**
 * Resolves the document URI for a diagnostic's filename.
 */
function resolveDiagnosticUri(
  primaryUri: vscode.Uri,
  filename: string | undefined,
): vscode.Uri {
  if (
    !filename ||
    filename === '<stdin>' ||
    filename === '<test>' ||
    filename === '<validate>'
  ) {
    return primaryUri;
  }
  const resolved = path.isAbsolute(filename)
    ? filename
    : path.resolve(path.dirname(primaryUri.fsPath), filename);
  return vscode.Uri.file(resolved);
}

/**
 * Recursively collects leaf errors (errors without non-empty `details`).
 */
function collectLeafErrors(error: RenderError, out: RenderError[]): void {
  if (error.details && error.details.length > 0) {
    for (const detail of error.details) {
      collectLeafErrors(detail, out);
    }
    return;
  }
  out.push(error);
}

/**
 * Converts a leaf error to one VSCode diagnostic with a full 1-based →
 * 0-based range when end positions are available.
 */
function buildDiagnostic(error: RenderError): vscode.Diagnostic {
  const range = diagnosticRange(error);

  let severity = vscode.DiagnosticSeverity.Error;
  if (error.severity === 'warning' || error.type.includes('Warning')) {
    severity = vscode.DiagnosticSeverity.Warning;
  }

  const diagnostic = new vscode.Diagnostic(range, error.message, severity);
  diagnostic.source = 'pml';
  diagnostic.code = error.type;
  return diagnostic;
}

/**
 * Converts 1-based half-open PML positions to a 0-based VSCode range.
 */
function diagnosticRange(error: RenderError): vscode.Range {
  if (error.line === undefined || error.column === undefined) {
    return new vscode.Range(0, 0, 0, 0);
  }

  const startLine = Math.max(0, error.line - 1);
  const startChar = Math.max(0, error.column - 1);
  let endLine = error.end_line !== undefined
    ? Math.max(0, error.end_line - 1)
    : startLine;
  let endChar = error.end_column !== undefined
    ? Math.max(0, error.end_column - 1)
    : startChar;

  // VSCode requires start <= end.
  if (endLine < startLine || (endLine === startLine && endChar < startChar)) {
    endLine = startLine;
    endChar = startChar;
  }

  return new vscode.Range(startLine, startChar, endLine, endChar);
}

/**
 * Recursively converts a `RenderError` (and its `details`, if any) into
 * `vscode.Diagnostic` values, appending them to the supplied array.
 */
function flattenDiagnostics(
  error: RenderError,
  diagnostics: vscode.Diagnostic[],
): void {
  if (error.details && error.details.length > 0) {
    for (const detail of error.details) {
      flattenDiagnostics(detail, diagnostics);
    }
    return;
  }
  diagnostics.push(buildDiagnostic(error));
}
