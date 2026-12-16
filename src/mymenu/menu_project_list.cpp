#include "Config.h"

#ifdef ENABLE_SCREEN

	#include "mymenu/menu_project_list.h"

	#include "menuitems_actionlist.h"
	#include "menu_messages.h"

	#include "project.h"
	#include "project_index.h"

	enum class ProjectListAction : uint8_t {
		LOAD,
		SAVE_OVER,
		SAVE_NEW,
	};

	// the longest name that fits beside the number in a row, on a 240px wide screen
	static const uint8_t ROW_NAME_LENGTH = 15;

	// titles are in small text: "Project 7 blue-otter"
	static const uint8_t PROJECT_TITLE_SIZE = 40;

	static bool is_loaded_project(int number) {
		return number == project->getProjectNumber();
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

	// "Load project 7?" then Yes / Cancel; Yes acts and goes back to the project list
	class ProjectConfirmSource : public ActionListSource {
		public:
			void prepare(ProjectListAction action, int number) {
				this->action = action;
				this->number = number;
			}

			virtual uint8_t count() override { return 3; }

			virtual void row_text(uint8_t index, char *out, size_t size) override {
				if (index == 0)
					format_prompt(out, size);
				else if (index == 1)
					snprintf(out, size, "  Yes");
				else
					snprintf(out, size, "  Cancel");
			}

			virtual bool row_selectable(uint8_t index) override { return index > 0; }

			virtual const char *title() override {
				format_project_title(number, title_text, sizeof(title_text));
				return title_text;
			}

			virtual void detail_text(uint8_t, char *out, size_t size) override {
				format_project_detail(number, out, size);
			}

			virtual ActionListResult on_select(uint8_t index, ActionListNavigator &navigator) override {
				if (index != 1) return ActionListResult::POP;

				run();
				// back to the project list, past the actions list if we came through it
				while (navigator.pop()) {}
				return ActionListResult::STAY;
			}

		private:
			ProjectListAction action = ProjectListAction::LOAD;
			int number = 0;
			char title_text[PROJECT_TITLE_SIZE] = "";

			void format_prompt(char *out, size_t size) {
				if (action == ProjectListAction::SAVE_NEW)
					snprintf(out, size, "Save all to new %i?", number);
				else if (action == ProjectListAction::SAVE_OVER)
					snprintf(out, size, "Overwrite %i?", number);
				else if (is_loaded_project(number))
					snprintf(out, size, "Reload project %i?", number);
				else
					snprintf(out, size, "Load project %i?", number);
			}

			void run() {
				if (action == ProjectListAction::LOAD) {
					project->loadProjectNumber(number);
					messages_log_add_fmt("Loaded project %i", number);
					return;
				}

				if (action == ProjectListAction::SAVE_NEW) {
					const int saved_to = project->save_everything_to_new();
					if (saved_to >= 0)
						messages_log_add_fmt("Saved everything to new project %i", saved_to);
					else
						messages_log_add_fmt("Save everything to new project FAILED");
					return;
				}

				if (project->save_everything_to(number))
					messages_log_add_fmt("Saved everything to project %i", number);
				else
					messages_log_add_fmt("Save everything to project %i FAILED", number);
			}
	};

	// what to do with one saved project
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

				if (row == Row::LOAD)
					confirm->prepare(ProjectListAction::LOAD, number);
				else
					confirm->prepare(ProjectListAction::SAVE_OVER, number);
				navigator.push(confirm);
				return ActionListResult::STAY;
			}

			virtual uint32_t generation() override {
				return project_index.generation() * 31u + (uint32_t)project->getProjectNumber();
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

	// row 0 saves to a new number; then one row per saved project, in number order
	class ProjectListSource : public ActionListSource {
		public:
			ProjectListSource(ProjectActionsSource *actions, ProjectConfirmSource *confirm)
				: actions(actions), confirm(confirm) {}

			static const uint8_t NEW_ROW = 0;

			virtual uint8_t count() override {
				uint16_t projects = project_index.count();
				if (projects > 254)
					projects = 254;
				return (uint8_t)(projects + 1);
			}

			virtual void row_text(uint8_t index, char *out, size_t size) override {
				if (index == NEW_ROW) {
					snprintf(out, size, "+ New: save to %i", project_index.lowest_free());
					return;
				}
				format_project_row(project_index.at(index - 1), out, size);
			}

			// the loaded project is green
			virtual uint16_t row_colour(uint8_t index) override {
				if (index != NEW_ROW && is_loaded_project(project_index.at(index - 1).number))
					return GREEN;
				return 0;
			}

			virtual const char *title() override { return "Projects"; }

			virtual void detail_text(uint8_t index, char *out, size_t size) override {
				if (index == NEW_ROW) {
					snprintf(out, size, "Lowest unused number");
					return;
				}
				format_project_detail(project_index.at(index - 1).number, out, size);
			}

			virtual ActionListResult on_select(uint8_t index, ActionListNavigator &navigator) override {
				if (index == NEW_ROW) {
					confirm->prepare(ProjectListAction::SAVE_NEW, project_index.lowest_free());
					navigator.push(confirm);
					return ActionListResult::STAY;
				}

				actions->prepare(project_index.at(index - 1).number);
				navigator.push(actions);
				return ActionListResult::STAY;
			}

			virtual uint32_t generation() override {
				return project_index.generation() * 31u + (uint32_t)project->getProjectNumber();
			}

			// the row showing this project, or -1 if it isn't saved
			int row_for_project(int number) {
				const int index = project_index.find(number);
				if (index < 0) return -1;

				return index + 1;
			}

		private:
			ProjectActionsSource *actions;
			ProjectConfirmSource *confirm;
	};

	static ProjectConfirmSource project_confirm_source;
	static ProjectActionsSource project_actions_source(&project_confirm_source);
	static ProjectListSource project_list_source(&project_actions_source, &project_confirm_source);

	class ProjectListMenuItem : public ActionListMenuItem {
		public:
			static const uint8_t COMPACT_ROWS = 4;
			static const uint8_t OPEN_ROWS = 6;
			static const uint8_t ROW_TEXT_SIZE = 2;
			static const uint8_t DETAIL_TEXT_SIZE = 1;

			ProjectListMenuItem() : ActionListMenuItem("Projects", &project_list_source, COMPACT_ROWS, OPEN_ROWS) {
				set_row_text_size(ROW_TEXT_SIZE);
				set_show_detail(true, DETAIL_TEXT_SIZE);
			}

			// open on the loaded project rather than the New row
			virtual bool action_opened() override {
				if (!ActionListMenuItem::action_opened()) return false;

				const int row = project_list_source.row_for_project(project->getProjectNumber());
				for (int i = 0 ; i < row ; i++)
					navigator.move(1);
				return true;
			}

		protected:
			// closed: the New row, then the loaded project and its neighbours
			virtual int display_compact(Coord pos, bool selected, bool opened) override {
				tft->setCursor(pos.x, pos.y);
				pos.y = header(label, pos, selected, opened);
				tft->setCursor(pos.x, pos.y);
				begin_lines(pos.y);

				const uint8_t columns = text_columns();
				const uint8_t count = project_list_source.count();
				print_row(&project_list_source, ProjectListSource::NEW_ROW, false, columns, pos.x);

				const uint8_t project_rows = count - 1;
				if (project_rows == 0) {
					colours(false, tft->halfbright_565(default_colour()), BLACK);
					print_line("(no saved projects)", columns, pos.x);
					colours(false, default_colour(), BLACK);
					return end_lines();
				}

				uint8_t shown = COMPACT_ROWS - 1;
				if (project_rows < shown)
					shown = project_rows;

				// centre on the loaded project, keeping the window inside the list
				int first = 1;
				const int loaded_row = project_list_source.row_for_project(project->getProjectNumber());
				if (loaded_row > 0)
					first = loaded_row - 1;
				if (first < 1)
					first = 1;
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

#endif
