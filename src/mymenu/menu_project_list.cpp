#include "Config.h"

#ifdef ENABLE_SCREEN

	#include "mymenu/menu_project_list.h"

	#include "menuitems_actionlist.h"
	#include "menu_messages.h"

	#include "project.h"
	#include "project_index.h"
	#include "starter_defaults.h"

	// the longest name that fits beside the number in a row, on a 240px wide screen
	static const uint8_t ROW_NAME_LENGTH = 15;

	// titles are in small text: "Project 7 blue-otter"
	static const uint8_t PROJECT_TITLE_SIZE = 40;

	// rows in big text, with a detail line under them in small text
	static const uint8_t ROW_TEXT_SIZE = 2;
	static const uint8_t DETAIL_TEXT_SIZE = 1;

	static bool is_loaded_project(int number) {
		return number == project->getProjectNumber();
	}

	static bool is_queued_project(int number) {
		return number == project->get_queued_project();
	}

	// changes when the list needs redrawing: a rescan, a load, or a load queued or cancelled
	static uint32_t project_list_generation() {
		return project_index.generation() * 31u
			+ (uint32_t)project->getProjectNumber() * 7u
			+ (uint32_t)(project->get_queued_project() + 1);
	}

	static void format_project_title(int number, char *out, size_t size) {
		snprintf(out, size, "Project %i %s", number, project_index.name_of(number));
	}

	// "7    blue-otter", or "7    2026-12-13" if it has no name
	static void format_project_row(const ProjectIndexEntry &entry, char *out, size_t size) {
		if (entry.name[0] != '\0') {
			snprintf(out, size, "%-4i %s", entry.number, entry.name);
			return;
		}

		char saved_text[24];
		format_project_saved(entry.saved, saved_text, sizeof(saved_text), false);
		snprintf(out, size, "%-4i %s", entry.number, saved_text);
	}

	// the detail line for a project: "Saved 2026-12-13 14:32", or "<name> 2026-12-13 14:32"
	// if the name is too long to be shown in full in its row
	static void format_project_detail(int number, char *out, size_t size) {
		if (is_queued_project(number)) {
			snprintf(out, size, "Loads at the next phrase");
			return;
		}

		const int index = project_index.find(number);
		if (index < 0) {
			snprintf(out, size, "Not saved yet");
			return;
		}

		char saved_text[24];
		const ProjectIndexEntry &entry = project_index.at(index);
		format_project_saved(entry.saved, saved_text, sizeof(saved_text));
		if (strlen(entry.name) > ROW_NAME_LENGTH)
			snprintf(out, size, "%s %s", entry.name, saved_text);
		else
			snprintf(out, size, "Saved %s", saved_text);
	}

	static void log_save_result(bool ok, int number) {
		if (ok)
			messages_log_add_fmt("Saved everything to project %i", number);
		else
			messages_log_add_fmt("Save everything to project %i FAILED", number);
	}

	// ---- the choices at the end of a save ----

	enum class SaveChoice : uint8_t {
		SAVE,               // no tweaks to ask about
		STORE_TWEAKS,       // keep them in the playing clips and scene
		TWEAKS_TO_PROJECT,  // keep them in the project
		WITHOUT_TWEAKS,
		CANCEL,
	};

	// Yes / Cancel; or, with tweaks that aren't stored anywhere (and so would be lost on reload),
	// where to keep them.
	class SaveChoices {
		public:
			// counts the unstored tweaks; call when the choices are about to be shown
			void refresh() {
				lanes = project->unstored_tweak_lanes();
				modulation = project->unstored_tweak_modulation();
			}

			uint8_t count() const {
				if (has_tweaks())
					return 4;
				return 2;
			}

			SaveChoice at(uint8_t index) const {
				if (!has_tweaks()) {
					if (index == 0) return SaveChoice::SAVE;
					return SaveChoice::CANCEL;
				}
				if (index == 0) return SaveChoice::STORE_TWEAKS;
				if (index == 1) return SaveChoice::TWEAKS_TO_PROJECT;
				if (index == 2) return SaveChoice::WITHOUT_TWEAKS;
				return SaveChoice::CANCEL;
			}

			static SaveTweaks tweaks_for(SaveChoice choice) {
				if (choice == SaveChoice::STORE_TWEAKS) return SaveTweaks::STORE;
				if (choice == SaveChoice::WITHOUT_TWEAKS) return SaveTweaks::LEAVE_OUT;
				return SaveTweaks::TO_PROJECT;
			}

			void row_text(uint8_t index, char *out, size_t size) const {
				const char *text = "Cancel";
				switch (at(index)) {
					case SaveChoice::SAVE:
						text = "Yes";
						break;
					case SaveChoice::STORE_TWEAKS:
						text = "Keep in clips/scene";
						break;
					case SaveChoice::TWEAKS_TO_PROJECT:
						text = "Keep in project";
						break;
					case SaveChoice::WITHOUT_TWEAKS:
						text = "Save without them";
						break;
					case SaveChoice::CANCEL:
						break;
				}
				snprintf(out, size, "%s", text);
			}

			// What the selected choice means. False if there are no tweaks to mention.
			bool detail_text(uint8_t index, char *out, size_t size) const {
				if (!has_tweaks()) return false;

				switch (at(index)) {
					case SaveChoice::TWEAKS_TO_PROJECT:
						snprintf(out, size, "Heard when no clip or scene changes it");
						return true;
					case SaveChoice::WITHOUT_TWEAKS:
						snprintf(out, size, "Lost when you load this project");
						return true;
					default:
						snprintf(out, size, "Tweaks: %u lanes, %u modulation", (unsigned)lanes, (unsigned)modulation);
						return true;
				}
			}

		private:
			uint8_t lanes = 0;
			uint16_t modulation = 0;

			bool has_tweaks() const {
				return lanes > 0
					|| modulation > 0;
			}
	};

	// ---- confirming a load, or a save over another project, from the project list ----

	enum class ProjectListAction : uint8_t {
		LOAD,
		SAVE_OVER,
	};

	// "Load project 7?" then Yes / Cancel (and for saves, the tweak choices).
	// Acting goes back to the project list.
	class ProjectConfirmSource : public ActionListSource {
		public:
			void prepare(ProjectListAction action, int number) {
				this->action = action;
				this->number = number;
			}

			virtual void on_enter() override {
				choices.refresh();
			}

			// the prompt, then the choices
			virtual uint8_t count() override {
				if (action == ProjectListAction::SAVE_OVER)
					return 1 + choices.count();
				return 4;
			}

			virtual void row_text(uint8_t index, char *out, size_t size) override {
				if (index == 0) {
					format_prompt(out, size);
					return;
				}
				if (action == ProjectListAction::SAVE_OVER) {
					choices.row_text(index - 1, out, size);
					return;
				}

				if (index == 1)
					snprintf(out, size, "Now");
				else if (index == 2)
					snprintf(out, size, "At next phrase");
				else
					snprintf(out, size, "Cancel");
			}

			virtual bool row_selectable(uint8_t index) override { return index > 0; }

			virtual const char *title() override {
				format_project_title(number, title_text, sizeof(title_text));
				return title_text;
			}

			virtual void detail_text(uint8_t index, char *out, size_t size) override {
				if (
					action == ProjectListAction::SAVE_OVER
					&& index > 0
					&& choices.detail_text(index - 1, out, size)
				)
					return;

				format_project_detail(number, out, size);
			}

			virtual ActionListResult on_select(uint8_t index, ActionListNavigator &navigator) override {
				if (index == 0) return ActionListResult::STAY;

				if (action == ProjectListAction::LOAD) {
					if (index == 1) {
						project->loadProjectNumber(number);
						messages_log_add_fmt("Loaded project %i", number);
					} else if (index == 2) {
						// stopped: loads straight away
						if (project->queue_project_load(number))
							messages_log_add_fmt("Project %i loads at the next phrase", number);
						else
							messages_log_add_fmt("Loaded project %i (not playing)", number);
					} else {
						return ActionListResult::POP;
					}
				} else {
					const SaveChoice choice = choices.at(index - 1);
					if (choice == SaveChoice::CANCEL) return ActionListResult::POP;

					log_save_result(project->save_everything_to(number, SaveChoices::tweaks_for(choice)), number);
				}

				// back to the project list, past the actions list
				while (navigator.pop()) {}
				return ActionListResult::STAY;
			}

		private:
			ProjectListAction action = ProjectListAction::LOAD;
			int number = 0;
			SaveChoices choices;
			char title_text[PROJECT_TITLE_SIZE] = "";

			void format_prompt(char *out, size_t size) {
				if (action == ProjectListAction::SAVE_OVER)
					snprintf(out, size, "Overwrite %i?", number);
				else if (is_loaded_project(number))
					snprintf(out, size, "Reload project %i?", number);
				else
					snprintf(out, size, "Load project %i?", number);
			}
	};

	// ---- what to do with one saved project ----

	class ProjectActionsSource : public ActionListSource {
		public:
			ProjectActionsSource(ProjectConfirmSource *confirm) : confirm(confirm) {}

			void prepare(int number) {
				this->number = number;
			}

			virtual uint8_t count() override {
				if (is_loaded_project(number))
					return 2;
				return 3;
			}

			virtual void row_text(uint8_t index, char *out, size_t size) override {
				const Row row = row_at(index);
				if (row == Row::NEW_NAME)
					snprintf(out, size, "New random name");
				else if (row == Row::SAVE_OVER)
					snprintf(out, size, "Save over");
				else if (is_queued_project(number))
					snprintf(out, size, "Cancel queued load");
				else if (is_loaded_project(number))
					snprintf(out, size, "Reload");
				else
					snprintf(out, size, "Load");
			}

			virtual const char *title() override {
				format_project_title(number, title_text, sizeof(title_text));
				return title_text;
			}

			virtual void detail_text(uint8_t, char *out, size_t size) override {
				format_project_detail(number, out, size);
			}

			virtual ActionListResult on_select(uint8_t index, ActionListNavigator &navigator) override {
				const Row row = row_at(index);
				if (row == Row::NEW_NAME) {
					// stay here, to try another if you don't like it
					if (!project_index.save_generated_name(number))
						messages_log_add_fmt("Couldn't rename project %i", number);
					return ActionListResult::STAY;
				}

				if (
					row == Row::LOAD
					&& is_queued_project(number)
				) {
					project->cancel_queued_load();
					messages_log_add_fmt("Queued load of project %i cancelled", number);
					return ActionListResult::STAY;
				}

				if (row == Row::LOAD)
					confirm->prepare(ProjectListAction::LOAD, number);
				else
					confirm->prepare(ProjectListAction::SAVE_OVER, number);
				navigator.push(confirm);
				return ActionListResult::STAY;
			}

			virtual uint32_t generation() override {
				return project_list_generation();
			}

		private:
			enum class Row : uint8_t {
				LOAD,
				SAVE_OVER,
				NEW_NAME,
			};

			ProjectConfirmSource *confirm;
			int number = 0;
			char title_text[PROJECT_TITLE_SIZE] = "";

			// there's no Save over for the loaded project: "Save everything" does that
			Row row_at(uint8_t index) {
				if (index == 0) return Row::LOAD;
				if (index == 1 && !is_loaded_project(number)) return Row::SAVE_OVER;
				return Row::NEW_NAME;
			}
	};

	// ---- the project list: one row per saved project, in number order ----

	class ProjectListSource : public ActionListSource {
		public:
			ProjectListSource(ProjectActionsSource *actions) : actions(actions) {}

			virtual uint8_t count() override {
				uint16_t projects = project_index.count();
				if (projects > 255)
					projects = 255;
				return (uint8_t)projects;
			}

			virtual void row_text(uint8_t index, char *out, size_t size) override {
				format_project_row(project_index.at(index), out, size);
			}

			// the loaded project is green
			virtual uint16_t row_colour(uint8_t index) override {
				if (is_loaded_project(project_index.at(index).number))
					return GREEN;
				if (is_queued_project(project_index.at(index).number))
					return YELLOW;
				return 0;
			}

			virtual const char *title() override { return "Projects"; }

			virtual void detail_text(uint8_t index, char *out, size_t size) override {
				format_project_detail(project_index.at(index).number, out, size);
			}

			virtual ActionListResult on_select(uint8_t index, ActionListNavigator &navigator) override {
				actions->prepare(project_index.at(index).number);
				navigator.push(actions);
				return ActionListResult::STAY;
			}

			virtual uint32_t generation() override {
				return project_list_generation();
			}

		private:
			ProjectActionsSource *actions;
	};

	static ProjectConfirmSource project_confirm_source;
	static ProjectActionsSource project_actions_source(&project_confirm_source);
	static ProjectListSource project_list_source(&project_actions_source);

	class ProjectListMenuItem : public ActionListMenuItem {
		public:
			static const uint8_t COMPACT_ROWS = 3;
			static const uint8_t OPEN_ROWS = 6;

			ProjectListMenuItem() : ActionListMenuItem("Projects", &project_list_source, COMPACT_ROWS, OPEN_ROWS) {
				set_row_text_size(ROW_TEXT_SIZE);
				set_show_detail(true, DETAIL_TEXT_SIZE);
			}

			// open on the loaded project
			virtual bool action_opened() override {
				if (!ActionListMenuItem::action_opened()) return false;

				const int row = project_index.find(project->getProjectNumber());
				for (int i = 0 ; i < row ; i++)
					navigator.move(1);
				return true;
			}

		protected:
			// closed: the loaded project and its neighbours
			virtual int display_compact(Coord pos, bool selected, bool opened) override {
				tft->setCursor(pos.x, pos.y);
				pos.y = header(label, pos, selected, opened);
				tft->setCursor(pos.x, pos.y);
				begin_lines(pos.y);

				const uint8_t columns = text_columns();
				const uint8_t count = project_list_source.count();
				if (count == 0) {
					colours(false, tft->halfbright_565(default_colour()), BLACK);
					print_line("(no saved projects)", columns, pos.x);
					colours(false, default_colour(), BLACK);
					return end_lines();
				}

				uint8_t shown = COMPACT_ROWS;
				if (count < shown)
					shown = count;

				// centre on the loaded project, keeping the window inside the list
				int first = 0;
				const int loaded_row = project_index.find(project->getProjectNumber());
				if (loaded_row > 0)
					first = loaded_row - 1;
				if (first + shown > count)
					first = count - shown;

				for (int row = first ; row < first + shown ; row++)
					print_row(&project_list_source, (uint8_t)row, false, columns, pos.x);

				colours(false, default_colour(), BLACK);
				return end_lines();
			}
	};

	MenuItem *make_project_list_menu_item() {
		return new ProjectListMenuItem();
	}

	// ---- the save items, outside the list ----

	enum class SaveKind : uint8_t {
		EVERYTHING,     // the loaded project, to its own number
		NEW_SONG,       // to the lowest unused number, with a new name
		NEW_EMPTY,      // a new song from the startup settings, with no clips
		NEW_RANDOMISED, // the same, with a randomised chord progression
	};

	// Closed: where it would save to. Opened: the choices (with the tweak question if needed).
	class SaveSource : public ActionListSource {
		public:
			SaveSource(SaveKind kind) : kind(kind) {}

			// a new song rather than a save: just Start / Cancel
			bool starts_new_song() const {
				return kind == SaveKind::NEW_EMPTY || kind == SaveKind::NEW_RANDOMISED;
			}

			virtual void on_enter() override {
				choices.refresh();
			}

			// where it saves to, then the choices (a new empty song doesn't save tweaks: just Start / Cancel)
			virtual uint8_t count() override {
				if (starts_new_song())
					return 3;
				return 1 + choices.count();
			}

			virtual void row_text(uint8_t index, char *out, size_t size) override {
				if (
					index > 0
					&& starts_new_song()
				) {
					if (index == 1)
						snprintf(out, size, "Start it");
					else
						snprintf(out, size, "Cancel");
					return;
				}
				if (index > 0) {
					choices.row_text(index - 1, out, size);
					return;
				}

				if (
					kind == SaveKind::NEW_SONG
					|| starts_new_song()
				) {
					snprintf(out, size, "To %i", project_index.lowest_free());
					return;
				}
				const int number = project->getProjectNumber();
				const char *name = project_index.name_of(number);
				if (name[0] == '\0')
					snprintf(out, size, "To %i", number);
				else
					snprintf(out, size, "%i %s", number, name);
			}

			virtual bool row_selectable(uint8_t index) override { return index > 0; }

			virtual void detail_text(uint8_t index, char *out, size_t size) override {
				if (kind == SaveKind::NEW_EMPTY) {
					// the loaded project isn't saved first
					snprintf(out, size, "Startup settings, no clips. Save first?");
					return;
				}
				if (kind == SaveKind::NEW_RANDOMISED) {
					snprintf(out, size, "Startup settings, random chords. Save first?");
					return;
				}
				if (
					index > 0
					&& choices.detail_text(index - 1, out, size)
				)
					return;

				if (kind == SaveKind::NEW_SONG)
					snprintf(out, size, "It gets a new name");
				else
					format_project_detail(project->getProjectNumber(), out, size);
			}

			virtual ActionListResult on_select(uint8_t index, ActionListNavigator &) override {
				if (index == 0) return ActionListResult::STAY;

				if (starts_new_song()) {
					if (index != 1) return ActionListResult::CLOSE;

					int started = -1;
					if (kind == SaveKind::NEW_RANDOMISED)
						started = start_new_randomised_song();	// include/starter_defaults.h
					else
						started = project->start_new_project();
					if (started < 0) {
						messages_log_add_fmt("Couldn't start a new song");
						return ActionListResult::CLOSE;
					}
					messages_log_add_fmt("New song %i %s", started, project_index.name_of(started));
					return ActionListResult::CLOSE;
				}

				const SaveChoice choice = choices.at(index - 1);
				if (choice == SaveChoice::CANCEL) return ActionListResult::CLOSE;

				const SaveTweaks tweaks = SaveChoices::tweaks_for(choice);
				if (kind == SaveKind::EVERYTHING) {
					const int number = project->getProjectNumber();
					log_save_result(project->save_everything(tweaks), number);
					return ActionListResult::CLOSE;
				}

				const int saved_to = project->save_everything_to_new(tweaks);
				if (saved_to >= 0)
					messages_log_add_fmt("Saved everything to new project %i", saved_to);
				else
					messages_log_add_fmt("Save everything to new project FAILED");
				return ActionListResult::CLOSE;
			}

			virtual uint32_t generation() override {
				return project_list_generation();
			}

		private:
			SaveKind kind;
			SaveChoices choices;
	};

	static SaveSource save_everything_source(SaveKind::EVERYTHING);
	static SaveSource save_new_song_source(SaveKind::NEW_SONG);
	static SaveSource new_empty_song_source(SaveKind::NEW_EMPTY);
	static SaveSource new_randomised_song_source(SaveKind::NEW_RANDOMISED);

	class SaveMenuItem : public ActionListMenuItem {
		public:
			static const uint8_t COMPACT_ROWS = 1;      // just where it saves to
			static const uint8_t OPEN_ROWS = 5;         // where it saves to, and up to 4 choices

			SaveMenuItem(const char *label, SaveSource *source)
				: ActionListMenuItem(label, source, COMPACT_ROWS, OPEN_ROWS) {
				set_row_text_size(ROW_TEXT_SIZE);
				set_show_detail(true, DETAIL_TEXT_SIZE);
			}

		protected:
			// closed: just where it saves to, not the choices
			virtual int display_compact(Coord pos, bool selected, bool opened) override {
				tft->setCursor(pos.x, pos.y);
				pos.y = header(label, pos, selected, opened);
				tft->setCursor(pos.x, pos.y);
				begin_lines(pos.y);
				print_row(root_source, 0, false, text_columns(), pos.x);
				colours(false, default_colour(), BLACK);
				return end_lines();
			}
	};

	MenuItem *make_save_everything_menu_item() {
		return new SaveMenuItem("Save everything", &save_everything_source);
	}

	MenuItem *make_save_new_song_menu_item() {
		return new SaveMenuItem("Save as new song", &save_new_song_source);
	}

	MenuItem *make_new_empty_song_menu_item() {
		return new SaveMenuItem("New empty song", &new_empty_song_source);
	}

	MenuItem *make_new_randomised_song_menu_item() {
		return new SaveMenuItem("New song (randomise)", &new_randomised_song_source);
	}

#endif
