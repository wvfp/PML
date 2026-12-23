import * as path from 'path';
import * as fs from 'fs';
import * as vscode from 'vscode';
import {
  ProjectBuildReport,
  ProjectManifest,
  binaryPath,
  findManifest,
  publishProjectDiagnostics,
  readManifest,
  runProject,
  summarize,
} from './project';

// ─── Tree nodes ──────────────────────────────────────────────────────────────

export type NodeKind = 'family' | 'asset' | 'variant' | 'message';

export class ProjectNode {
  constructor(
    public readonly kind: NodeKind,
    public readonly label: string,
    public readonly parent?: ProjectNode,
    public readonly assetId?: string,
    public readonly detail?: ProjectManifest,
  ) {}
}

// ─── Provider ────────────────────────────────────────────────────────────────

export class ProjectTreeProvider implements vscode.TreeDataProvider<ProjectNode> {
  private readonly _onDidChange = new vscode.EventEmitter<ProjectNode | undefined>();
  readonly onDidChangeTreeData = this._onDidChange.event;

  private manifest: ProjectManifest | null = null;
  private manifestPath: string | null = null;
  /** asset id (with "/variant") → build status from the last run. */
  private status = new Map<string, string>();

  refresh(): void {
    this.manifestPath = findManifest();
    this.manifest = this.manifestPath ? readManifest(this.manifestPath) : null;
    if (!this.manifest) {
      this.status.clear();
    }
    this._onDidChange.fire(undefined);
  }

  get manifestFile(): string | null {
    return this.manifestPath;
  }

  get projectName(): string {
    return this.manifest?.name ?? '(no project)';
  }

  applyReport(report: ProjectBuildReport): void {
    this.status.clear();
    for (const a of report.assets ?? []) {
      if (!a.id) {
        continue;
      }
      const key = a.variant ? `${a.id}/${a.variant}` : a.id;
      this.status.set(key, a.status ?? '');
    }
    this._onDidChange.fire(undefined);
  }

  getTreeItem(node: ProjectNode): vscode.TreeItem {
    if (node.kind === 'message') {
      const item = new vscode.TreeItem(node.label, vscode.TreeItemCollapsibleState.None);
      item.iconPath = new vscode.ThemeIcon('info');
      return item;
    }
    if (node.kind === 'family') {
      const item = new vscode.TreeItem(node.label, vscode.TreeItemCollapsibleState.Expanded);
      item.iconPath = new vscode.ThemeIcon('folder-library');
      item.contextValue = 'pmlFamily';
      return item;
    }
    if (node.kind === 'asset') {
      const item = new vscode.TreeItem(node.label, vscode.TreeItemCollapsibleState.Collapsed);
      const status = this.status.get(node.label);
      item.description = status ? `${node.parent?.label ?? ''} · ${status}` : node.parent?.label;
      item.iconPath = new vscode.ThemeIcon(statusIcon(status));
      item.contextValue = 'pmlAsset';
      item.tooltip = node.detail?.assets
        .find(a => a.id === node.label)?.template ?? node.label;
      item.command = {
        command: 'pml.project.revealAsset',
        title: 'Reveal asset source',
        arguments: [node],
      };
      return item;
    }
    const variant = node.label;
    const key = `${node.assetId}/${variant}`;
    const status = this.status.get(key);
    const item = new vscode.TreeItem(variant, vscode.TreeItemCollapsibleState.None);
    item.description = status;
    item.iconPath = new vscode.ThemeIcon(statusIcon(status));
    item.contextValue = 'pmlVariant';
    return item;
  }

  getChildren(node?: ProjectNode): ProjectNode[] {
    if (!node) {
      if (!this.manifest) {
        return [new ProjectNode('message', 'No pml.project.json found in this workspace')];
      }
      const families = new Map<string, number>();
      for (const a of this.manifest.assets ?? []) {
        const family = a.family ?? a.id.split('/')[0] ?? 'assets';
        families.set(family, (families.get(family) ?? 0) + 1);
      }
      return [...families.entries()]
        .sort((x, y) => x[0].localeCompare(y[0]))
        .map(([family, count]) =>
          new ProjectNode('family', `${family} (${count})`, undefined, undefined,
            this.manifest ?? undefined));
    }
    if (node.kind === 'family' && this.manifest) {
      const family = node.label.replace(/\s*\(\d+\)$/, '');
      return (this.manifest.assets ?? [])
        .filter(a => (a.family ?? a.id.split('/')[0]) === family)
        .sort((x, y) => x.id.localeCompare(y.id))
        .map(a => new ProjectNode('asset', a.id, node, a.id, this.manifest ?? undefined));
    }
    if (node.kind === 'asset' && this.manifest) {
      const asset = (this.manifest.assets ?? []).find(a => a.id === node.label);
      const variants = asset?.variants ?? [];
      return variants
        .map(v => v.id)
        .filter((id): id is string => Boolean(id))
        .map(id => new ProjectNode('variant', id, node, node.label));
    }
    return [];
  }
}

function statusIcon(status?: string): string {
  switch (status) {
    case 'built': return 'check';
    case 'cached': return 'database';
    case 'failed': return 'error';
    default: return 'symbol-method';
  }
}

// ─── Commands ────────────────────────────────────────────────────────────────

export function registerProjectFeature(
  context: vscode.ExtensionContext,
  diagnostics: vscode.DiagnosticCollection,
  onOutput: (text: string) => void,
): { provider: ProjectTreeProvider; runBuild: () => Promise<void> } {
  const provider = new ProjectTreeProvider();
  provider.refresh();

  const watcher = vscode.workspace.createFileSystemWatcher('**/pml.project.json');
  watcher.onDidCreate(() => provider.refresh());
  watcher.onDidChange(() => provider.refresh());
  watcher.onDidDelete(() => provider.refresh());
  context.subscriptions.push(watcher);

  context.subscriptions.push(
    vscode.window.registerTreeDataProvider('pmlProjects', provider),
  );

  const requireManifest = (): string | undefined => {
    const manifest = provider.manifestFile;
    if (!manifest) {
      vscode.window.showWarningMessage(
        `No ${'pml.project.json'} found. Set "pml.project.manifest" or add one to the workspace.`,
      );
      return undefined;
    }
    return manifest;
  };

  const run = async (
    title: string,
    subcommand: string,
    extra: string[],
    kind: 'build' | 'validate',
  ): Promise<void> => {
    const manifest = requireManifest();
    if (!manifest) {
      return;
    }
    const outcome = await vscode.window.withProgress(
      { location: vscode.ProgressLocation.Notification, title, cancellable: false },
      async () => {
        const result = await runProject(context, subcommand, ['--manifest', manifest, ...extra]);
        publishProjectDiagnostics(diagnostics, manifest, result.report);
        provider.applyReport(result.report);
        const line = summarize(result.report, kind);
        const errors = (result.report.diagnostics ?? [])
          .filter(d => d.severity === 'error').length;
        const failed = result.report.counts?.failed ?? 0;
        onOutput(`[${subcommand}] ${provider.projectName}: ${line}`);
        if (result.stderr.trim()) {
          onOutput(result.stderr.trim());
        }
        return { line, ok: result.report.success !== false && errors === 0 && failed === 0 };
      },
    );
    const text = `PML ${subcommand}: ${outcome.line}`;
    if (outcome.ok) {
      vscode.window.showInformationMessage(text);
    } else {
      vscode.window.showWarningMessage(text);
    }
  };

  const runBuild = () => run('PML: building project…', 'build', [], 'build');

  context.subscriptions.push(
    vscode.commands.registerCommand('pml.project.build', runBuild),
    vscode.commands.registerCommand('pml.project.validate', () =>
      run('PML: validating project…', 'validate', [], 'validate')),
    vscode.commands.registerCommand('pml.project.refresh', () => provider.refresh()),
    vscode.commands.registerCommand('pml.project.openOutput', async () => {
      const manifest = requireManifest();
      if (!manifest) {
        return;
      }
      const model = readManifest(manifest);
      const outDir = path.resolve(path.dirname(manifest), model?.out ?? 'dist');
      if (!fs.existsSync(outDir)) {
        vscode.window.showInformationMessage(`Output folder not built yet: ${outDir}`);
        return;
      }
      await vscode.commands.executeCommand('revealFileInOS', vscode.Uri.file(outDir));
    }),
    vscode.commands.registerCommand('pml.project.revealAsset', async (node?: ProjectNode) => {
      const manifest = requireManifest();
      if (!manifest || !node?.label) {
        return;
      }
      const model = readManifest(manifest);
      const asset = model?.assets.find(a => a.id === node.label);
      const target = asset?.source
        ? path.resolve(path.dirname(manifest), asset.source)
        : manifest;
      if (fs.existsSync(target)) {
        await vscode.window.showTextDocument(vscode.Uri.file(target), { preview: true });
      }
    }),
  );

  return { provider, runBuild };
}

/** Exposed for tests/diagnostics: the binary the project feature will spawn. */
export function projectBinary(context: vscode.ExtensionContext): string {
  return binaryPath(context);
}